#include "data_import.h"
#include "data_manifest.h"
#include "launcher/core/integrity/data_sha256.h"
#include "shared/saves/layer_archive.h"
#include "data_zip.h"

#include <chrono>
#include <cstdio>
#include <fstream>
#include <memory>
#include <mutex>
#if defined(__linux__)
#include <fcntl.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace pal4::launcher {
namespace {
using namespace data_detail;
std::mutex importMutex;
constexpr auto pending = ".openpal4-data-import-pending";
constexpr auto staging = ".openpal4-data-stage";

fs::path Path(Text s) {
    return fs::path(std::u8string_view(reinterpret_cast<const char8_t *>(s.data()), s.size()));
}
std::string Filename(const fs::path &p) {
    const auto s = p.filename().u8string();
    return std::string(reinterpret_cast<const char *>(s.data()), s.size());
}
fs::file_status Status(const fs::path &path) {
    const auto status = fs::symlink_status(path);
    Check(!fs::is_symlink(status), ImportErrorCode::SymlinkForbidden);
    return status;
}
bool Directory(const fs::path &path) {
    const auto status = Status(path);
    Check(!fs::exists(status) || fs::is_directory(status), ImportErrorCode::DirOccupied);
    return fs::is_directory(status);
}
void EnsureDirectory(const fs::path &path) {
    if (Directory(path))
        return;
    fs::create_directories(path);
    Check(Directory(path), ImportErrorCode::MkdirFailed);
}

// Resolve case variants left by an existing PC installation, enumerating each
// directory at most once. Do not follow directory links or choose an alias.
class Lookup {
    const DataLocations &locations;
    using Names = std::map<std::string, fs::path>;
    std::map<fs::path, Names> cache;

  public:
    explicit Lookup(const DataLocations &where) : locations(where) {}
    fs::path Child(const fs::path &dir, Text name) {
        auto [folder, newFolder] = cache.try_emplace(dir);
        auto &names = folder->second;
        if (newFolder && Directory(dir))
            for (const auto &entry : fs::directory_iterator(dir)) {
                const auto actual = Filename(entry.path());
                std::string key;
                try {
                    key = ComponentKey(locations, actual, true);
                } catch (const std::runtime_error &) {
                    continue;
                } // unrelated names outside the portable set
                auto [it, inserted] = names.emplace(key, entry.path());
                if (!inserted)
                    it->second.clear();
            }
        const auto found = names.find(ComponentKey(locations, name));
        if (found == names.end())
            return dir / Path(name);
        Check(!found->second.empty(), ImportErrorCode::CaseDuplicate);
        Status(found->second);
        return found->second;
    }
    fs::path Resolve(Text name) {
        auto dir = locations.root;
        for (;;) {
            auto slash = name.find('/');
            dir = Child(dir, name.substr(0, slash));
            if (slash == Text::npos)
                return dir;
            name.remove_prefix(slash + 1);
        }
    }
};
bool Nonempty(const fs::path &p) {
    return fs::is_regular_file(Status(p)) && fs::file_size(p) > 0;
}
bool HasFile(const fs::path &dir) {
    if (!Directory(dir))
        return false;
    for (const auto &item : fs::recursive_directory_iterator(dir))
        if (fs::is_regular_file(Status(item.path())))
            return true;
    return false;
}
// Older Android launchers pre-created gamedata/{Music,PALWorld,PALSound}
// even before the first import. Saves, empty directories and unrelated files
// are not evidence of installed game data. A zero-byte CPK is evidence.
bool HasGameResources(Lookup &lookup, const fs::path &data) {
    for (auto name : cpks)
        if (fs::exists(Status(lookup.Child(data, name))))
            return true;
    if (fs::exists(Status(lookup.Child(data, "PALSound.cpk"))))
        return true;
    for (auto name : folders)
        if (HasFile(lookup.Child(data, name)))
            return true;
    return HasFile(lookup.Child(data, "PALSound"));
}
ImportIssue UiError(const fs::path &root) {
    auto base = root;
    for (auto part : {"mods", "openpal4", "gamedatas", "ui"}) {
        base /= part;
        if (!Directory(base))
            break;
    }
    if (!Directory(base) || !Directory(base / "layouts") ||
        !fs::is_regular_file(Status(base / "layouts/MainWindow.rml"))) {
        if (!Directory(root / "ui"))
            return ImportErrorCode::MissingUiLayout;
        base = root / "ui/rmlui";
        if (!Directory(base) || !Directory(base / "layouts"))
            return ImportErrorCode::MissingUiLayout;
    }
    for (const auto name : markers) {
        auto member = base / Path(name);
        if (!fs::is_regular_file(Status(member)) || (name != "font-metrics.txt" && !fs::file_size(member)))
            return ImportIssue{ImportErrorCode::MissingUiFile, std::string(name)};
    }
    return {};
}
std::set<unsigned> Occupied(const fs::path &dir) {
    std::set<unsigned> result;
    if (Directory(dir))
        for (const auto &file : fs::directory_iterator(dir))
            if (auto slot = Slot(Lower(Filename(file.path()))))
                result.insert(*slot);
    return result;
}
void ResetStage(const fs::path &dir) {
    if (!Directory(dir))
        return;
    for (const auto &file : fs::directory_iterator(dir)) {
        const auto name = Filename(file.path());
        Check(name.size() <= 6 && Digits(name) && fs::is_regular_file(Status(file.path())),
              ImportErrorCode::StageUnexpected);
        fs::remove(file.path());
    }
    fs::remove(dir);
}
struct Stage {
    fs::path dir;
    explicit Stage(const fs::path &root, const char *name = staging) : dir(root / name) {
        ResetStage(dir);
        Check(fs::create_directory(dir), ImportErrorCode::StageCreateFailed);
    }
    ~Stage() {
        try {
            ResetStage(dir);
        } catch (...) { /* a later import retries cleanup */
        }
    }
};
using Output = std::unique_ptr<std::FILE, decltype(&std::fclose)>;
Output CreateExclusive(const fs::path &path) {
#ifdef _WIN32
    Output out(_wfopen(path.c_str(), L"wbx"), std::fclose);
#else
    Output out(std::fopen(path.c_str(), "wbx"), std::fclose);
#endif
    Check(bool(out), ImportErrorCode::CreateFileFailed);
    return out;
}
void Publish(const DataLocations &locations, const Entry &file) {
    EnsureDirectory(file.target.parent_path());
    Check(!fs::exists(Status(file.target)), ImportErrorCode::NoOverwrite);
    if (locations.publish)
        return locations.publish(file.stage, file.target);
    // No replacing rename. Windows CRT and libnx reject an occupied target.
#ifdef _WIN32
    Check(_wrename(file.stage.c_str(), file.target.c_str()) == 0, ImportErrorCode::InstallFailed);
#elif defined(__SWITCH__)
    fs::rename(file.stage, file.target);
#else
#if defined(__linux__) && defined(SYS_renameat2)
    if (syscall(SYS_renameat2, AT_FDCWD, file.stage.c_str(), AT_FDCWD, file.target.c_str(), 1u) == 0)
        return;
#endif
    // POSIX link creates the destination only when absent; Stage unlinks its
    // private name later. Do not fall back to an overwriting POSIX rename.
    fs::create_hard_link(file.stage, file.target);
#endif
}
struct Meter {
    const DataProgress &progress;
    std::uint64_t done{}, total{};
    void Advance(std::uint64_t count) {
        done += count;
        if (progress && !progress(done, total))
            throw ImportError(ImportErrorCode::Cancelled);
    }
};

// Track only destinations created by this commit. If publication fails, an
// earlier, usable installation must not become hidden behind a new marker.
class Publication {
    const DataLocations &locations;
    std::vector<const Entry *> installed;
    std::size_t moves;

  public:
    Publication(const DataLocations &where, std::size_t capacity) : locations(where), moves(capacity) {
        installed.reserve(capacity);
        if (moves && locations.publishing)
            locations.publishing(0, moves);
    }
    void Add(const Entry &e) {
        Publish(locations, e);
        installed.push_back(&e);
        if (locations.publishing)
            locations.publishing(installed.size(), moves);
    }
    void AddSlot(const std::vector<Entry *> &files) {
        // A slot becomes visible to the game only after its previews.
        for (const auto *entry : files)
            if (entry->target.extension() != ".dat")
                Add(*entry);
        for (const auto *entry : files)
            if (entry->target.extension() == ".dat")
                Add(*entry);
    }
    bool Rollback() noexcept {
        bool clean = true;
        for (auto it = installed.rbegin(); it != installed.rend(); ++it) {
            std::error_code ec;
            const auto &e = **it;
            if (e.directory) {
                // Undo the no-replace directory move, never recursively delete a live folder.
                if (fs::exists(e.stage, ec) || ec) {
                    clean = false;
                    continue;
                }
                fs::rename(e.target, e.stage, ec);
            } else {
                fs::remove(e.target, ec);
            }
            if (ec)
                clean = false;
        }
        return clean;
    }
};

Manifest ReadIndex(StoredZip &zip, const DataLocations &locations, PackageKind kind) {
    Check(zip.Next() == "manifest.tsv" && zip.Size() <= 8u << 20, ImportErrorCode::UnsupportedPackage);
    std::string document(static_cast<std::size_t>(zip.Size()), '\0');
    zip.Payload(document.data(), document.size());
    return ParseManifest(document, locations, kind);
}

void CheckSpace(const fs::path &root, std::uint64_t required) {
    std::error_code spaceError;
    const auto space = fs::space(root, spaceError);
    if (!spaceError && space.available < required)
        throw ImportError(ImportIssue{ImportErrorCode::Space, std::to_string((required - space.available + 1048575) / 1048576)});
}

using SlotPlan = std::map<unsigned, std::vector<Entry *>>;

// An S4 DAT is the complete commit. Keep the incoming bytes verbatim: never
// rebuild a missing MOD's layer, and never let a stale preview win over it.
void VerifyLayeredDat(std::span<const std::byte> bytes, Text name) {
    try {
        const auto archive = pal4::portable::DecodeLayerArchive(bytes);
        const auto base = archive.base;
        // NativeGameSaveSummaryReader reads a counted marker then a 0x34-byte
        // GameSaveHeader. Full role and world checks belong to the game.
        Check(archive.layered && base.size() >= 4 + 0x34, ImportErrorCode::BaseSaveHeaderMissing);
        std::uint32_t length{};
        for (unsigned i = 0; i < 4; ++i)
            length |= std::to_integer<std::uint32_t>(base[i]) << (8 * i);
        Check(length <= base.size() - 4 - 0x34, ImportErrorCode::BaseSaveHeaderTruncated);
    } catch (const std::exception &) {
        throw ImportError(ImportIssue{ImportErrorCode::Layer, std::string(name)});
    }
}

void VerifyMembers(StoredZip &zip, Manifest &manifest, const Stage &stage, Meter &meter, PackageKind kind,
                   SlotPlan &slots) {
    std::vector<char> buffer(256 * 1024);
    std::set<unsigned> layered;
    meter.Advance(0);
    unsigned nextFile = 0;
    std::set<fs::path> prepared;
    for (std::size_t i = 0; i < manifest.entries.size(); ++i) {
        const auto &name = zip.Next();
        const auto found = manifest.entries.find(name);
        Check(found != manifest.entries.end() && !found->second.seen && zip.Size() == found->second.size,
              ImportErrorCode::ManifestMismatch);
        auto &e = found->second;
        e.seen = true;
        Output out(nullptr, std::fclose);
        if (!e.target.empty()) {
            if (kind == PackageKind::data && !e.grouped && fs::exists(Status(e.target))) {
                Check(!e.slot && fs::is_regular_file(Status(e.target)) && fs::file_size(e.target) == e.size,
                      ImportIssue{ImportErrorCode::FileDiff, name});
                std::ifstream installed(e.target, std::ios::binary);
                DataSha256 hash;
                for (auto left = e.size; left;) {
                    const auto count = static_cast<std::size_t>(std::min<std::uint64_t>(left, buffer.size()));
                    Check(bool(installed.read(buffer.data(), count)), ImportIssue{ImportErrorCode::AssetRead, name});
                    hash.Update(buffer.data(), count);
                    meter.Advance(count);
                    left -= count;
                }
                Check(installed && hash.Finish() == e.digest, ImportIssue{ImportErrorCode::AssetDiff, name});
            } else {
                if (e.stage.empty())
                    e.stage = stage.dir / std::to_string(++nextFile);
                else if (prepared.insert(e.stage.parent_path()).second)
                    EnsureDirectory(e.stage.parent_path());
                out = CreateExclusive(e.stage);
            }
        }
        DataSha256 hash;
        std::optional<std::vector<std::byte>> envelope;
        while (zip.Size()) {
            const bool first = zip.Size() == e.size;
            auto count = static_cast<std::size_t>(std::min<std::uint64_t>(zip.Size(), buffer.size()));
            zip.Payload(buffer.data(), count);
            hash.Update(buffer.data(), count);
            if (first && e.slot && name.ends_with(".dat") && Text(buffer.data(), count).starts_with("P4LAY"))
                envelope.emplace().reserve(static_cast<std::size_t>(e.size)); // bounded to 64 MiB
            if (envelope) {
                const auto chunk = std::as_bytes(std::span(buffer.data(), count));
                envelope->insert(envelope->end(), chunk.begin(), chunk.end());
            }
            if (out)
                Check(std::fwrite(buffer.data(), 1, count, out.get()) == count, ImportErrorCode::WriteFailedSpace);
            meter.Advance(count);
        }
        if (out)
            Check(std::fclose(out.release()) == 0, ImportErrorCode::WriteFailed);
        Check(hash.Finish() == e.digest, ImportIssue{ImportErrorCode::AssetHash, name});
        if (envelope) {
            VerifyLayeredDat(*envelope, name);
            layered.insert(*e.slot);
        }
    }
    zip.Finish();
    // All cache members still had to pass ZIP, CRC and manifest validation.
    // Removing a stage name from the plan does not remove its staged file;
    // Stage owns and cleans it, including on cancellation.
    for (const auto id : layered) {
        auto found = slots.find(id);
        if (found == slots.end()) continue;
        std::erase_if(found->second, [](Entry *entry) {
            if (entry->target.extension() == ".dat") return false;
            entry->stage.clear();
            return true;
        });
    }
    meter.Advance(0); // last cancellation point before publication
}

// On removable Android storage, moving thousands of files out of one flat
// directory can take longer than writing the payload. Build *new* trees in
// their final layout, still using VerifyMembers for every CRC and SHA-256.
// Existing trees stay on the ordinary per-file, conflict-checked merge path.
std::vector<Entry> PlanTrees(const DataLocations &locations, Lookup &lookup, Manifest &manifest) {
    std::vector<Entry> groups;
    if (locations.treeStage.empty() || !locations.publish)
        return groups;
    Check(Directory(locations.treeStage) && fs::is_empty(locations.treeStage), ImportErrorCode::StageMustBeEmpty);
    for (const Text prefix : {Text("gamedata/"), ui}) {
        const auto first = manifest.entries.lower_bound(prefix);
        if (first == manifest.entries.end() || !first->first.starts_with(prefix))
            continue;
        Entry group;
        group.target = lookup.Resolve(prefix.substr(0, prefix.size() - 1));
        if (Directory(group.target))
            continue;
        group.directory = true;
        group.stage = locations.treeStage / group.target.filename();
        Check(fs::create_directory(group.stage), ImportErrorCode::StageDirFailed);
        for (auto it = first; it != manifest.entries.end() && it->first.starts_with(prefix); ++it) {
            auto &member = it->second;
            const auto relative = Path(Text(it->first).substr(prefix.size()));
            member.stage = group.stage / relative;
            member.target = group.target / relative;
            member.grouped = true;
        }
        groups.push_back(std::move(group));
    }
    return groups;
}

DataImportResult Install(const DataLocations &locations, std::istream &stream, bool wantSaves,
                         const DataProgress &progress) {
    StoredZip zip(stream);
    auto manifest = ReadIndex(zip, locations, PackageKind::data);
    const auto &root = locations.root;
    Check(!root.empty(), ImportErrorCode::DataLocationEmpty);
    EnsureDirectory(root);
    if (!manifest.hasUi) {
        const auto error = UiError(root);
        Check(error.empty(), error);
    }
    const auto marker = root / pending;
    const bool interrupted = fs::exists(Status(marker));
    if (interrupted)
        Check(fs::is_regular_file(Status(marker)), ImportErrorCode::MarkerInvalid);
    DataImportResult result;
    SlotPlan saves;
    std::vector<Entry> groups;
    std::uint64_t required = 0;
    Meter meter{progress, 0, manifest.total};
    {
        Lookup lookup(locations);
        groups = PlanTrees(locations, lookup, manifest);
        for (auto &[name, e] : manifest.entries) {
            if (e.grouped) {
                required += e.size;
                continue;
            }
            if (e.slot) {
                if (wantSaves) {
                    e.target = Path(name);
                    saves[*e.slot].push_back(&e);
                }
                continue;
            }
            e.target = lookup.Resolve(name);
            const auto state = Status(e.target);
            if (!fs::exists(state))
                required += e.size;
            else {
                Check(fs::is_regular_file(state) && fs::file_size(e.target) == e.size,
                      ImportIssue{ImportErrorCode::AssetDiff, name});
                meter.total += e.size;
            }
        }
        if (!saves.empty()) {
            Check(!locations.saveDirectory.empty(), ImportErrorCode::SaveLocationEmpty);
            const auto dir =
                lookup.Child(locations.saveDirectory.parent_path(), Filename(locations.saveDirectory));
            const auto occupied = Occupied(dir);
            for (auto &[id, files] : saves) {
                bool dat = false;
                for (const auto *e : files)
                    if (e->target.extension() == ".dat")
                        dat = true;
                if (occupied.contains(id) || !dat) {
                    ++result.skippedSlots;
                    for (auto *e : files)
                        e->target.clear();
                    files.clear();
                    continue;
                }
                for (auto *e : files) {
                    e->target = dir / (std::to_string(id) + e->target.extension().string());
                    required += e->size;
                }
            }
        }
    }
    Stage stage(root);
    CheckSpace(root, required);
    VerifyMembers(zip, manifest, stage, meter, PackageKind::data, saves);
    auto moves = groups.size();
    for (const auto &[name, e] : manifest.entries)
        if (!e.grouped && !e.stage.empty())
            ++moves;
    Publication installed(locations, moves);
    if (!interrupted)
        CreateExclusive(marker);
    try {
        for (const auto &group : groups)
            installed.Add(group);
        for (const auto &[name, e] : manifest.entries)
            if (!e.slot && !e.grouped && !e.stage.empty())
                installed.Add(e);
        // One package is one publication. A failure installing a late save
        // must roll back earlier new slots and resources, not existing files.
        std::optional<std::set<unsigned>> occupied;
        for (const auto &[id, files] : saves) {
            if (files.empty())
                continue;
            if (!occupied)
                occupied = Occupied(files.front()->target.parent_path());
            if (occupied->contains(id)) {
                ++result.skippedSlots;
                continue;
            }
            installed.AddSlot(files);
            ++result.savedSlots;
        }
        // Power loss leaves a marker. A retry hashes published members, skips
        // matching files and completes the missing ones before removing it.
        Check(fs::remove(marker), ImportErrorCode::FinalizeFailed);
    } catch (...) {
        if (installed.Rollback() && !interrupted) {
            std::error_code ignored;
            fs::remove(marker, ignored);
        }
        throw;
    }
    return result;
}

// A slot includes every native save/preview alias, including legacy zero padding.
// Never enumerate subdirectories, unrelated files, or the game data root.
using Originals = std::map<fs::path, std::pair<std::uintmax_t, fs::file_time_type>>;
Originals SelectedFiles(const fs::path &dir, const SlotPlan &plan) {
    Originals result;
    for (const auto &item : fs::directory_iterator(dir)) {
        const auto slot = Slot(Lower(Filename(item.path())));
        if (!slot || !plan.contains(*slot))
            continue;
        Check(fs::is_regular_file(Status(item.path())), ImportErrorCode::SaveNotRegular);
        result.emplace(item.path(), std::make_pair(item.file_size(), item.last_write_time()));
    }
    return result;
}
fs::path BackupDirectory(const fs::path &dir) {
    const auto base = dir / ".openpal4-save-backups";
    EnsureDirectory(base);
    auto id =
        std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch())
            .count();
    for (unsigned attempt = 0; attempt < 10000; ++attempt) {
        auto backup = base / std::to_string(id + attempt);
        if (fs::create_directory(backup))
            return backup;
    }
    throw ImportError(ImportErrorCode::BackupMkdirFailed);
}

// Keep the original files in a fresh backup directory. Make and verify a
// separate rollback copy before moving any originals. Rollback then needs no
// allocation on a full SD card and no JNI calls with a pending Java exception.
struct SaveBackup {
    fs::path original, rollback, backup;
};
std::string CopyDigest(const fs::path &path, std::uint64_t length, std::FILE *copy, std::vector<char> &buffer,
                       Meter &meter) {
    std::ifstream in(path, std::ios::binary);
    Check(bool(in), ImportErrorCode::ReadExistingSaveFailed);
    DataSha256 hash;
    while (length) {
        const auto n = static_cast<std::size_t>(std::min<std::uint64_t>(length, buffer.size()));
        Check(bool(in.read(buffer.data(), n)), ImportErrorCode::BackupReadFailed);
        if (copy)
            Check(std::fwrite(buffer.data(), 1, n, copy) == n, ImportErrorCode::BackupWriteFailed);
        hash.Update(buffer.data(), n);
        meter.Advance(n);
        length -= n;
    }
    Check(in.peek() == std::char_traits<char>::eof() && !in.bad(), ImportErrorCode::BackupChanged);
    return hash.Finish();
}
DataImportResult InstallSaves(const DataLocations &locations, std::istream &stream, bool overwrite,
                              const DataProgress &progress) {
    StoredZip zip(stream);
    auto manifest = ReadIndex(zip, locations, PackageKind::saves);
    const auto &dir = locations.saveDirectory;
    Check(!dir.empty(), ImportErrorCode::SaveLocationEmpty);
    EnsureDirectory(dir);
    Stage stage(dir, ".openpal4-save-stage");
    SlotPlan plan;
    for (auto &[name, e] : manifest.entries)
        plan[*e.slot].push_back(&e);
    DataImportResult result;
    auto skipOccupied = [&] {
        for (auto id : Occupied(dir))
            if (plan.erase(id))
                ++result.skippedSlots;
    };
    if (!overwrite)
        skipOccupied();
    std::uint64_t required = 0;
    for (auto &[name, e] : manifest.entries) {
        if (!plan.contains(*e.slot))
            continue;
        e.target = dir / (std::to_string(*e.slot) + Path(name).extension().string());
        required += e.size;
    }
    const auto originals = overwrite ? SelectedFiles(dir, plan) : Originals{};
    Meter meter{progress, 0, manifest.total};
    for (const auto &[file, stamp] : originals) {
        Check(stamp.first <= (UINT64_MAX - meter.total) / 2, ImportErrorCode::SaveTooLarge);
        required += stamp.first;
        meter.total += stamp.first * 2;
    }
    CheckSpace(dir, required);
    VerifyMembers(zip, manifest, stage, meter, PackageKind::saves, plan);
    std::vector<SaveBackup> copies;
    if (!originals.empty()) {
        std::vector<char> buffer(256 * 1024);
        for (const auto &[file, stamp] : originals) {
            Check(fs::is_regular_file(Status(file)), ImportErrorCode::SaveChanged);
            const auto rollback = stage.dir / std::to_string(manifest.entries.size() + copies.size() + 1);
            auto output = CreateExclusive(rollback);
            const auto digest = CopyDigest(file, stamp.first, output.get(), buffer, meter);
            Check(std::fclose(output.release()) == 0 &&
                      digest == CopyDigest(rollback, stamp.first, nullptr, buffer, meter),
                  ImportErrorCode::BackupVerifyFailed);
            copies.push_back({file, rollback, {}});
        }
    }
    if (!overwrite)
        skipOccupied();
    else
        Check(SelectedFiles(dir, plan) == originals, ImportErrorCode::SaveChangedRetry);

    std::size_t moves = 0;
    for (const auto &[id, files] : plan)
        moves += files.size();
    Publication installed(locations, moves);
    if (!copies.empty()) {
        const auto backup = BackupDirectory(dir);
        for (auto &item : copies)
            item.backup = backup / item.original.filename();
    }
    std::size_t moved = 0;
    try {
        for (const auto &item : copies) {
            Check(!fs::exists(Status(item.backup)), ImportErrorCode::BackupExists);
            fs::rename(item.original, item.backup);
            ++moved;
        }
        // Publish previews before their DAT. All selected slots form one commit.
        for (const auto &[id, files] : plan) {
            installed.AddSlot(files);
            ++result.savedSlots;
        }
    } catch (...) {
        bool clean = installed.Rollback();
        while (moved) {
            const auto &item = copies[--moved];
            std::error_code error;
            const auto status = fs::symlink_status(item.original, error);
            if (status.type() == fs::file_type::not_found) {
                error.clear();
                fs::rename(item.rollback, item.original, error);
                if (!error)
                    continue;
            }
            clean = false;
        }
        Check(clean, ImportErrorCode::IncompleteSavesKept);
        throw;
    }
    return result;
}
} // namespace
ImportIssue DataReadinessError(const DataLocations &locations) {
    const ImportIssue notImported = ImportErrorCode::NotImportedYet;
    Text checking = "gamedata";
    try {
        const auto &root = locations.root;
        if (root.empty() || !Directory(root))
            return notImported;
        if (fs::exists(Status(root / pending)))
            return ImportErrorCode::InterruptedRetry;
        Lookup lookup(locations);
        const auto data = lookup.Child(root, "gamedata");
        if (!Directory(data))
            return notImported;
        for (auto name : cpks) {
            checking = name;
            if (!Nonempty(lookup.Child(data, name))) {
                if (name == cpks[0] && !HasGameResources(lookup, data))
                    return notImported;
                return ImportIssue{ImportErrorCode::IncompleteData, std::string(name)};
            }
        }
        for (auto name : folders) {
            checking = name;
            if (!HasFile(lookup.Child(data, name)))
                return ImportIssue{ImportErrorCode::EmptyDir, std::string(name)};
        }
        checking = "PALSound";
        if (!Nonempty(lookup.Child(data, "PALSound.cpk")) && !HasFile(lookup.Child(data, "PALSound")))
            return ImportErrorCode::MissingPalsound;
        checking = "ui";
        return UiError(root);
    } catch (const fs::filesystem_error &) {
        return ImportIssue{ImportErrorCode::CannotRead, std::string(checking)};
    } catch (const ImportError &e) {
        return e.issue;
    } catch (const std::runtime_error &) {
        return {ImportErrorCode::CannotRead, std::string(checking)};
    }
}
bool DataReady(const DataLocations &locations) noexcept {
    try {
        return DataReadinessError(locations).empty();
    } catch (...) {
        return false;
    }
}
DataImportResult ImportDataPackage(const DataLocations &locations, std::istream &package, bool wantSaves,
                                   const DataProgress &progress) {
    std::unique_lock guard(importMutex, std::try_to_lock);
    Check(guard.owns_lock(), ImportErrorCode::BusyAnother);
    try {
        return Install(locations, package, wantSaves, progress);
    } catch (const fs::filesystem_error &) {
        throw ImportError(ImportErrorCode::DataDirInaccessible);
    }
}
DataImportResult ImportSavePackage(const DataLocations &locations, std::istream &package, bool overwrite,
                                   const DataProgress &progress) {
    std::unique_lock guard(importMutex, std::try_to_lock);
    Check(guard.owns_lock(), ImportErrorCode::BusyAnother);
    try {
        return InstallSaves(locations, package, overwrite, progress);
    } catch (const fs::filesystem_error &) {
        throw ImportError(ImportErrorCode::SaveDirInaccessible);
    }
}
} // namespace pal4::launcher
