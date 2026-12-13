#include "Dreamscapes/Generation/FailureReportStorage.h"
#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <iostream>

int main(int argc,char** argv) {
    QCoreApplication application(argc,argv);
    try {
        QTemporaryDir directory(QStringLiteral(DREAMSCAPES_TEST_DIRECTORY "/provider-report-XXXXXX"));
        if(!directory.isValid())throw std::runtime_error("Cannot allocate report fixture");
        QJsonObject report{{"reportPath",directory.filePath(QString::fromUtf8("한글/nested/report.json"))},
                           {"rawError","original model error"},{"revision",1}};
        const auto stored=dreamscapes::persistFailureReport(report);
        if(stored!=report)throw std::runtime_error("Successful persistence changed the original report");
        QFile file(report["reportPath"].toString());
        if(!file.open(QIODevice::ReadOnly)||QJsonDocument::fromJson(file.readAll()).object()!=report)
            throw std::runtime_error("Provider did not persist the complete nested Unicode report");
        file.close();
        for(int revision=2;revision<=33;++revision) {
            iiFileProvider::native::ReadFile snapshot(std::filesystem::path(file.fileName().toStdU16String()));
            const auto prior=snapshot.read(8192);
            report["revision"]=revision;
            const auto updated=dreamscapes::persistFailureReport(report);
            if(updated!=report)
                throw std::runtime_error("Report replacement failed: "+QJsonDocument(updated).toJson(QJsonDocument::Compact).toStdString());
            if(!file.open(QIODevice::ReadOnly))
                throw std::runtime_error("Cannot reopen replaced report: "+file.errorString().toStdString());
            const auto replaced=QJsonDocument::fromJson(file.readAll()).object();
            if(replaced!=report)
                throw std::runtime_error("Replaced report differs: "+QJsonDocument(replaced).toJson(QJsonDocument::Compact).toStdString());
            file.close();
            if(!snapshot.seek(0)||snapshot.read(8192)!=prior)
                throw std::runtime_error("Atomic publication changed an already-open report snapshot");
        }
        QFile blocker(directory.filePath("owned-user-file"));
        if(!blocker.open(QIODevice::WriteOnly)||blocker.write("preserve")!=8)
            throw std::runtime_error("Cannot create the preservation fixture");
        blocker.close();
        report["reportPath"]=blocker.fileName()+"/report.json";
        const auto failed=dreamscapes::persistFailureReport(report);
        if(failed["persistenceError"].toString().isEmpty()||failed["rawError"]!=report["rawError"]||
                !blocker.open(QIODevice::ReadOnly)||blocker.readAll()!="preserve")
            throw std::runtime_error("Persistence failure lost original evidence or existing user bytes");
        std::cout<<"Provider report storage passed\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
