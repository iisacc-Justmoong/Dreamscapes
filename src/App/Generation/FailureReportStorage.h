#pragma once
#include <iiFileProviderNative.h>
#include <QJsonDocument>
#include <QJsonObject>
#include <stdexcept>

namespace dreamscapes {
// Worker-only persistence using the SDK's atomic publication contract.
inline QJsonObject persistFailureReport(QJsonObject report) {
    const auto destination = report["reportPath"].toString();
    if (destination.isEmpty()) return report;
    try {
        const std::filesystem::path path(destination.toStdU16String());
        const auto bytes = QJsonDocument(report).toJson(QJsonDocument::Indented);
        iiFileProvider::native::File::write(path,
            std::string_view(bytes.constData(), static_cast<std::size_t>(bytes.size())));
    } catch (const std::exception& error) { report["persistenceError"] = QString::fromUtf8(error.what()); }
    return report;
}
}
