// Desktop-only QA helper. Never install generated fixtures as player saves.
// GAME_DATA PLAN.txt NEW_OUT_DIR; UTF-8 plan (literal backslashes):
// NAME "absolute source.dat" WORLD AREA DIFF|- [x y z [angle camera_mode [at_pose]]]
// AREA is physical, DIFF is logical; retain matching slots byte-for-byte unless
// explicitly relocating the party (e.g. a save about to trigger an encounter).
// Derived saves intentionally retain the donor's menu header, story and arena cache.
#include "core/characters/original_player_data.h"
#include "core/inventory/inventory_save.h"
#include "core/saves/game_save_snapshot.h"
#include "core/scene/arena_source.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace {
namespace fs = std::filesystem;
using namespace pal4::portable;

struct Request {
    std::string name, world, area, diff;
    fs::path source;
    std::optional<Point3> position;
    float angle{};
    std::optional<std::int32_t> mode;
    bool at_pose{};
};

std::string Upper(std::string s) {
    for (auto& c : s)
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    return s;
}

bool SafeName(const std::string& s) {
    constexpr auto valid = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-";
    if (s.empty() || s.size() > 100 || s.find_first_not_of(valid) != s.npos) return false;
    const auto key = Upper(s);
    if (key == "CON" || key == "PRN" || key == "AUX" || key == "NUL") return false;
    return !(key.size() == 4 && (key.starts_with("COM") || key.starts_with("LPT")) &&
             key.back() >= '0' && key.back() <= '9');
}

Request Parse(std::istringstream& input) {
    Request r;
    std::string path;
    input >> r.name >> std::ws;
    if (!SafeName(r.name) || input.get() != '"' || !std::getline(input, path, '"') ||
        path.find('\0') != path.npos || !(input >> r.world >> r.area >> r.diff))
        throw std::runtime_error("expected NAME \"absolute path\" WORLD AREA DIFF");
    r.source = std::u8string(path.begin(),path.end());
    if (!r.source.is_absolute() || !fs::is_regular_file(r.source))
        throw std::runtime_error("expected existing absolute source file");
    if (r.diff == "-") r.diff.clear();
    if (input >> std::ws && !input.eof()) {
        Point3 p{};
        for (auto& x : p)
            if (!(input >> x) || !std::isfinite(x)) throw std::runtime_error("invalid x y z");
        r.position = p;
        if (input >> std::ws && !input.eof()) {
            std::int32_t mode{};
            if (!(input >> r.angle >> mode) || !std::isfinite(r.angle) || mode < 0)
                throw std::runtime_error("expected angle and camera_mode");
            r.mode = mode;
            input >> std::ws;
            if (!input.eof()) {
                std::string option;
                input >> option >> std::ws;
                if (option != "at_pose" || !input.eof())
                    throw std::runtime_error("unexpected extra columns");
                r.at_pose = true;
            }
        }
    }
    return r;
}

// Use one roomy, gently sloped floor triangle per spatial cell, not one vote
// per triangle (which biases the pick toward tessellated edges and stairs).
Point3 PickPosition(const CollisionMesh& mesh) {
    struct Site { Point3 p; double radius; };
    std::vector<Site> sites;
    double x0 = 0, x1 = 0, z0 = 0, z1 = 0, sum = 0, cx = 0, cz = 0;
    for (const auto& t : mesh.floor) {
        const auto& [a,b,c] = t.points;
        const double ux = b[0]-a[0], uy = b[1]-a[1], uz = b[2]-a[2];
        const double vx = c[0]-a[0], vy = c[1]-a[1], vz = c[2]-a[2];
        const double area = std::abs(ux*vz-uz*vx);
        if (!(area > 1e-5 && std::hypot(uy*vz-uz*vy, ux*vy-uy*vx) <= 0.7*area)) continue;
        const double wa = std::hypot(ux-vx,uz-vz), wb = std::hypot(vx,vz), wc = std::hypot(ux,uz);
        const double perimeter = wa+wb+wc;
        Point3 p{};
        for (int i = 0; i < 3; ++i)
            p[i] = static_cast<float>((a[i]*wa+b[i]*wb+c[i]*wc)/perimeter);
        if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) continue;
        if (sites.empty()) { x0 = x1 = p[0]; z0 = z1 = p[2]; }
        x0 = std::min<double>(x0,p[0]); x1 = std::max<double>(x1,p[0]);
        z0 = std::min<double>(z0,p[2]); z1 = std::max<double>(z1,p[2]);
        cx += area*(double(a[0])+b[0]+c[0])/3;
        cz += area*(double(a[2])+b[2]+c[2])/3;
        sum += area;
        sites.push_back({p,area/perimeter});
    }
    if (sites.empty()) throw std::runtime_error("no walkable floor triangle");
    cx /= sum;
    cz /= sum;
    std::array<Site,16> cells{};
    for (const auto& s : sites) {
        const auto x = std::min(3,int(4*(s.p[0]-x0)/std::max(1.,x1-x0)));
        const auto z = std::min(3,int(4*(s.p[2]-z0)/std::max(1.,z1-z0)));
        auto& cell = cells[4*z+x];
        if (s.radius > cell.radius) cell = s;
    }
    // Bound linear collision queries independently of the floor triangle count.
    // Prefer ground continuity and several open sight lines near the area centroid.
    std::optional<Point3> best;
    double score = 0;
    for (const auto& [p,radius] : cells) {
        if (!radius) continue;
        const auto hit = FindFloor(mesh,p,2,2);
        if (!hit) continue;
        const auto [x,y,z] = hit->position;
        int supported = 0, open = 0;
        for (const auto& [dx,dz] : std::array<std::array<float,2>,4>{{{1,0},{-1,0},{0,1},{0,-1}}}) {
            const Point3 eye{x,y+50,z};
            if (SegmentBlocked(mesh,eye,{x+24*dx,y+50,z+24*dz})) continue;
            if (FindFloor(mesh,{x+24*dx,y,z+24*dz},18,18)) ++supported;
            if (!SegmentBlocked(mesh,eye,{x+350*dx,y+50,z+350*dz})) ++open;
        }
        const double distance = std::hypot(x-cx,z-cz)/std::max(1.,std::hypot(x1-x0,z1-z0));
        const double merit = supported*3 + open - 2*distance + std::min(1.,radius/60);
        if (!best || merit > score) { score = merit; best = hit->position; }
    }
    if (!best) throw std::runtime_error("no confirmed floor hit; provide coordinates");
    return *best;
}

template<class T>
T& Field(pal4::BinaryXmlNode& node, std::string_view name) {
    for (auto& a : node.attributes)
        if (a.name == name) return std::get<T>(a.value);
    throw std::runtime_error("missing save field: " + std::string(name));
}

void Rewrite(const fs::path& slot, std::size_t prefix_size, const GameSaveAfterInventoryState& state) {
    pal4::NativeGameSaveArchiveBuffer suffix;
    WriteGameSaveAfterInventory(suffix,state);
    std::vector<char> prefix(prefix_size);
    {
        std::ifstream in(slot,std::ios::binary);
        if (!in.read(prefix.data(),static_cast<std::streamsize>(prefix.size())))
            throw std::runtime_error("cannot read validated prefix");
    }
    std::ofstream out(slot,std::ios::binary);
    out.write(prefix.data(),static_cast<std::streamsize>(prefix.size()));
    out.write(reinterpret_cast<const char*>(suffix.Bytes().data()),
              static_cast<std::streamsize>(suffix.Bytes().size()));
    out.close();
    if (!out) throw std::runtime_error("cannot write private slot");
}

std::string Generate(const Request& r, const fs::path& root, ArenaSource& assets,
                     const OriginalDatabaseCatalogs& db, const EquipmentCatalog& equipment) {
    const auto& logical = r.diff.empty() ? r.area : r.diff;
    const auto desc = assets.ReadOriginalDescription(r.world,logical,db.scenes,r.area);
    assets.ReadOriginalSceneArchivePresence(r.world,r.area);

    const auto slot = root/"save"/"3.dat";
    {
        std::ifstream in(r.source,std::ios::binary);
        std::ofstream out(slot,std::ios::binary);
        out << in.rdbuf();
        out.close();
        if (!out || fs::file_size(slot) != fs::file_size(r.source))
            throw std::runtime_error("cannot stage donor");
    }
    pal4::NativeGameSaveArchiveReader archive;
    pal4::GameSaveHeader header;
    if (!archive.OpenSlot(root,3) || !archive.ReadMarker() || !archive.ReadHeader(header))
        throw std::runtime_error("invalid donor header");
    const auto game = ReadGameDataSaveSection(archive);
    Inventory inventory(db.properties);
    EquipmentInventory equipped(equipment);
    ReadInventorySaveSection(archive,inventory,equipped);
    const auto prefix = archive.Position();
    auto state = ReadGameSaveAfterInventory(archive);
    archive.Close();

    auto& world = Field<std::string>(state.arena,"world");
    auto& area = Field<std::string>(state.arena,"area");
    auto& diff = Field<std::string>(state.arena,"diff");
    auto& mode = Field<std::int32_t>(state.camera_manager,"current-camera-mode");
    auto& meta = state.player_manager.metadata;
    const bool exact = Upper(world) == Upper(r.world) && Upper(area) == Upper(r.area) &&
                       Upper(diff.empty() ? area : diff) == Upper(logical);
    if (!exact) {
        world = r.world;
        area = r.area;
        diff = r.diff;
    }
    const bool original = exact && !r.at_pose;
    if (!original) {
        meta.leader_position = r.position ? *r.position : PickPosition(assets.ReadOriginalCollision(world,area));
        if (r.mode) {
            meta.leader_rotation[1] = r.angle;
            mode = *r.mode;
        }
        Rewrite(slot,static_cast<std::size_t>(prefix),state);
    }
    auto check = ReadGameSaveSnapshot(root,3,db.properties,equipment);
    auto& tail = check.after_inventory;
    if (check.game_data != game || tail.player_manager != state.player_manager ||
        Field<std::string>(tail.arena,"world") != world || Field<std::string>(tail.arena,"area") != area ||
        Field<std::string>(tail.arena,"diff") != diff ||
        Field<std::int32_t>(tail.camera_manager,"current-camera-mode") != mode)
        throw std::runtime_error("snapshot readback mismatch");

    std::ostringstream row;
    row << (original ? "original" : r.position ? "specified" : "floor") << '\t'
        << world << '\t' << area << '\t' << (diff.empty() ? "-" : diff) << '\t'
        << desc.id << '\t' << game.mvar << std::setprecision(std::numeric_limits<float>::max_digits10);
    for (auto x : meta.leader_position) row << '\t' << x;
    row << '\t' << meta.leader_rotation[1] << '\t' << mode;
    const auto destination = root/(r.name + ".dat");
    if (fs::exists(destination)) throw std::runtime_error("destination exists");
    fs::rename(slot,destination);
    return row.str();
}

int Run(const fs::path& data, const fs::path& plan, const fs::path& root) {
    std::ifstream input(plan);
    if (!input) throw std::runtime_error("cannot open plan");
    const auto db = ReadOriginalDatabasePackage(data);
    const auto players = ReadOriginalPlayerData(db);
    ArenaSource assets(data);
    if (!fs::create_directory(root) || !fs::create_directory(root/"save"))
        throw std::runtime_error("output must be a new directory");
    std::ofstream report(root/"report.tsv");
    report.exceptions(std::ios::badbit | std::ios::failbit);
    report << "line\tname\tstatus\tkind\tworld\tarea\tdiff\tid\tstory\tx\ty\tz\tangle\tcamera_mode\terror\n";
    std::set<std::string> names;
    std::size_t number = 0, ok = 0, failed = 0;
    for (std::string line; std::getline(input,line);) {
        if (++number == 1 && line.starts_with("\xef\xbb\xbf")) line.erase(0,3);
        std::istringstream fields(line);
        fields >> std::ws;
        if (fields.eof() || fields.peek() == '#') continue;
        std::string name = "-";
        try {
            const auto r = Parse(fields);
            name = r.name;
            if (!names.insert(Upper(name)).second) throw std::runtime_error("duplicate output name");
            auto result = Generate(r,root,assets,db,players.equipment);
            report << number << '\t' << name << "\tok\t" << result << "\t\n";
            ++ok;
        } catch (const std::exception& e) {
            fs::remove(root/"save"/"3.dat");
            std::string message(e.what());
            for (auto& c : message) if (c == '\n' || c == '\r' || c == '\t') c = ' ';
            report << number << '\t' << name << "\terror" << std::string(12,'\t') << message << '\n';
            ++failed;
        }
        report.flush();
    }
    report.close();
    fs::remove(root/"save");
    if (!input.eof()) throw std::runtime_error("plan read failed");
    std::cout << "ok=" << ok << " failed=" << failed << '\n';
    return failed || !ok ? 1 : 0;
}
} // namespace

int main(int argc, char** argv) try {
    if (argc != 4) {
        std::cerr << "usage: scene_fixtures GAME_DATA PLAN.txt NEW_OUT_DIR\n";
        return 2;
    }
    return Run(argv[1],argv[2],argv[3]);
} catch (const std::exception& e) {
    std::cerr << "scene_fixtures: " << e.what() << '\n';
    return 2;
}
