#pragma once
#include "launcher/core/import/import_error.h"
#include "launcher/ui/i18n_generated.h"

namespace pal4::launcher::i18n {
inline std::string ImportMessage(const ImportIssue &issue, Locale locale = ActiveLocale()) {
    return issue.empty() ? std::string{} : Trf(locale, ImportKey(issue.code), {issue.argument});
}
} // namespace pal4::launcher::i18n
