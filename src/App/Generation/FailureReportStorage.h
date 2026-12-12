#pragma once
<<<<<<< Updated upstream
#include <iiFileProvider>
#include <iiFileProvider>
=======
#include <iiFileProviderNative.h>
>>>>>>> Stashed changes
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
<<<<<<< Updated upstream
        iiFileProvider::native::createDirectories(path.parent_path());
        auto staged = iiFileProvider::core::AtomicFile::create(path);
        if (!staged) throw std::runtime_error("Cannot create an atomic failure report: " + staged.error().native.message());
=======
>>>>>>> Stashed changes
        const auto bytes = QJsonDocument(report).toJson(QJsonDocument::Indented);
        iiFileProvider::native::File::write(path,
            std::string_view(bytes.constData(), static_cast<std::size_t>(bytes.size())));
    } catch (const std::exception& error) { report["persistenceError"] = QString::fromUtf8(error.what()); }
    return report;
}
}
