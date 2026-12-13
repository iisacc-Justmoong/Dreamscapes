#pragma once
#include <iiFileProvider>
#include <QJsonDocument>
#include <QJsonObject>
#include <exception>
#include <filesystem>
#include <string_view>

namespace dreamscapes {
// Persist on the worker through the provider's atomic publication boundary.
// The provider owns parent creation and replacement; failures are returned in
// the report without changing its original evidence. The caller owns the path.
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
