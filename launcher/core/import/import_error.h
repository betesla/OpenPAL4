#pragma once
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace pal4::launcher {
enum class ImportErrorCode {
    None,
    AssetDiff,
    AssetHash,
    AssetRead,
    BackupChanged,
    BackupExists,
    BackupMkdirFailed,
    BackupReadFailed,
    BackupVerifyFailed,
    BackupWriteFailed,
    BaseSaveHeaderMissing,
    BaseSaveHeaderTruncated,
    BusyAnother,
    Cancelled,
    CannotRead,
    CaseDuplicate,
    Crc,
    CreateFileFailed,
    DataDirInaccessible,
    DataLocationEmpty,
    DirOccupied,
    EmptyDir,
    EmptyResource,
    EntryConflict,
    FileDiff,
    FinalizeFailed,
    IncompleteData,
    IncompleteSavesKept,
    InstallFailed,
    InterruptedRetry,
    Layer,
    ManifestCountInvalid,
    ManifestHashInvalid,
    ManifestMismatch,
    MarkerInvalid,
    MissingData,
    MissingFolder,
    MissingPalsound,
    MissingPalsoundShort,
    MissingUi,
    MissingUiFile,
    MissingUiLayout,
    MkdirFailed,
    NoOverwrite,
    NotImportedYet,
    PathEncodingInvalid,
    PathInvalid,
    PathInvalidUtf8,
    PathNotNormalized,
    PathNotNormalizedSupported,
    RawCpkNotSupported,
    ReadExistingSaveFailed,
    ReservedName,
    ResourcePathInvalid,
    SaveChanged,
    SaveChangedRetry,
    SaveDirInaccessible,
    SaveLocationEmpty,
    SaveNotRegular,
    SaveOnlyEntries,
    SavePathInvalid,
    SavePkgEmpty,
    SavePkgUnpairedThumb,
    SaveTooLarge,
    SizeLimitExceeded,
    Space,
    StageCreateFailed,
    StageDirFailed,
    StageMustBeEmpty,
    StageUnexpected,
    SymlinkForbidden,
    UiPathInvalid,
    UnknownDir,
    UnsupportedPackage,
    VersionOrManifestInvalid,
    WriteFailed,
    WriteFailedSpace,
    ZipBadStructure,
    ZipReadIncomplete,
};

inline constexpr std::string_view ImportKey(ImportErrorCode code) {
    switch (code) {
    case ImportErrorCode::None: return {};
    case ImportErrorCode::AssetDiff: return "import.asset_diff";
    case ImportErrorCode::AssetHash: return "import.asset_hash";
    case ImportErrorCode::AssetRead: return "import.asset_read";
    case ImportErrorCode::BackupChanged: return "import.backup_changed";
    case ImportErrorCode::BackupExists: return "import.backup_exists";
    case ImportErrorCode::BackupMkdirFailed: return "import.backup_mkdir_failed";
    case ImportErrorCode::BackupReadFailed: return "import.backup_read_failed";
    case ImportErrorCode::BackupVerifyFailed: return "import.backup_verify_failed";
    case ImportErrorCode::BackupWriteFailed: return "import.backup_write_failed";
    case ImportErrorCode::BaseSaveHeaderMissing: return "import.base_save_header_missing";
    case ImportErrorCode::BaseSaveHeaderTruncated: return "import.base_save_header_truncated";
    case ImportErrorCode::BusyAnother: return "import.busy_another";
    case ImportErrorCode::Cancelled: return "import.cancelled";
    case ImportErrorCode::CannotRead: return "import.cannot_read";
    case ImportErrorCode::CaseDuplicate: return "import.case_duplicate";
    case ImportErrorCode::Crc: return "import.crc";
    case ImportErrorCode::CreateFileFailed: return "import.create_file_failed";
    case ImportErrorCode::DataDirInaccessible: return "import.data_dir_inaccessible";
    case ImportErrorCode::DataLocationEmpty: return "import.data_location_empty";
    case ImportErrorCode::DirOccupied: return "import.dir_occupied";
    case ImportErrorCode::EmptyDir: return "import.empty_dir";
    case ImportErrorCode::EmptyResource: return "import.empty_resource";
    case ImportErrorCode::EntryConflict: return "import.entry_conflict";
    case ImportErrorCode::FileDiff: return "import.file_diff";
    case ImportErrorCode::FinalizeFailed: return "import.finalize_failed";
    case ImportErrorCode::IncompleteData: return "import.incomplete_data";
    case ImportErrorCode::IncompleteSavesKept: return "import.incomplete_saves_kept";
    case ImportErrorCode::InstallFailed: return "import.install_failed";
    case ImportErrorCode::InterruptedRetry: return "import.interrupted_retry";
    case ImportErrorCode::Layer: return "import.layer";
    case ImportErrorCode::ManifestCountInvalid: return "import.manifest_count_invalid";
    case ImportErrorCode::ManifestHashInvalid: return "import.manifest_hash_invalid";
    case ImportErrorCode::ManifestMismatch: return "import.manifest_mismatch";
    case ImportErrorCode::MarkerInvalid: return "import.marker_invalid";
    case ImportErrorCode::MissingData: return "import.missing_data";
    case ImportErrorCode::MissingFolder: return "import.missing_folder";
    case ImportErrorCode::MissingPalsound: return "import.missing_palsound";
    case ImportErrorCode::MissingPalsoundShort: return "import.missing_palsound_short";
    case ImportErrorCode::MissingUi: return "import.missing_ui";
    case ImportErrorCode::MissingUiFile: return "import.missing_ui_file";
    case ImportErrorCode::MissingUiLayout: return "import.missing_ui_layout";
    case ImportErrorCode::MkdirFailed: return "import.mkdir_failed";
    case ImportErrorCode::NoOverwrite: return "import.no_overwrite";
    case ImportErrorCode::NotImportedYet: return "import.not_imported_yet";
    case ImportErrorCode::PathEncodingInvalid: return "import.path_encoding_invalid";
    case ImportErrorCode::PathInvalid: return "import.path_invalid";
    case ImportErrorCode::PathInvalidUtf8: return "import.path_invalid_utf8";
    case ImportErrorCode::PathNotNormalized: return "import.path_not_normalized";
    case ImportErrorCode::PathNotNormalizedSupported: return "import.path_not_normalized_supported";
    case ImportErrorCode::RawCpkNotSupported: return "import.raw_cpk_not_supported";
    case ImportErrorCode::ReadExistingSaveFailed: return "import.read_existing_save_failed";
    case ImportErrorCode::ReservedName: return "import.reserved_name";
    case ImportErrorCode::ResourcePathInvalid: return "import.resource_path_invalid";
    case ImportErrorCode::SaveChanged: return "import.save_changed";
    case ImportErrorCode::SaveChangedRetry: return "import.save_changed_retry";
    case ImportErrorCode::SaveDirInaccessible: return "import.save_dir_inaccessible";
    case ImportErrorCode::SaveLocationEmpty: return "import.save_location_empty";
    case ImportErrorCode::SaveNotRegular: return "import.save_not_regular";
    case ImportErrorCode::SaveOnlyEntries: return "import.save_only_entries";
    case ImportErrorCode::SavePathInvalid: return "import.save_path_invalid";
    case ImportErrorCode::SavePkgEmpty: return "import.save_pkg_empty";
    case ImportErrorCode::SavePkgUnpairedThumb: return "import.save_pkg_unpaired_thumb";
    case ImportErrorCode::SaveTooLarge: return "import.save_too_large";
    case ImportErrorCode::SizeLimitExceeded: return "import.size_limit_exceeded";
    case ImportErrorCode::Space: return "import.space";
    case ImportErrorCode::StageCreateFailed: return "import.stage_create_failed";
    case ImportErrorCode::StageDirFailed: return "import.stage_dir_failed";
    case ImportErrorCode::StageMustBeEmpty: return "import.stage_must_be_empty";
    case ImportErrorCode::StageUnexpected: return "import.stage_unexpected";
    case ImportErrorCode::SymlinkForbidden: return "import.symlink_forbidden";
    case ImportErrorCode::UiPathInvalid: return "import.ui_path_invalid";
    case ImportErrorCode::UnknownDir: return "import.unknown_dir";
    case ImportErrorCode::UnsupportedPackage: return "import.unsupported_package";
    case ImportErrorCode::VersionOrManifestInvalid: return "import.version_or_manifest_invalid";
    case ImportErrorCode::WriteFailed: return "import.write_failed";
    case ImportErrorCode::WriteFailedSpace: return "import.write_failed_space";
    case ImportErrorCode::ZipBadStructure: return "import.zip_bad_structure";
    case ImportErrorCode::ZipReadIncomplete: return "import.zip_read_incomplete";
    }
    return {};
}

struct ImportIssue {
    ImportErrorCode code;
    std::string argument;
    ImportIssue(ImportErrorCode value = ImportErrorCode::None, std::string arg = {})
        : code(value), argument(std::move(arg)) {}
    bool empty() const { return code == ImportErrorCode::None; }
    bool operator==(const ImportIssue &) const = default;
};

struct ImportError : std::runtime_error {
    ImportIssue issue;
    explicit ImportError(ImportIssue value)
        : std::runtime_error(std::string(ImportKey(value.code)) + ": " + value.argument),
          issue(std::move(value)) {}
};
} // namespace pal4::launcher
