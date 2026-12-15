#pragma once

#include "NativeCanvasFileModel.h"
#include "NativeArtboardExport.h"
#include <iiGUI/Desktop.h>
#include <iiSDKCore>
#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace dreamscapes::native {
// Result of an explicitly authorized file export. A failure can follow one or
// more successful exclusive creates; written retains those paths in order.
struct ArtboardFileResult final {
    std::vector<std::string> written;
    std::string error;
};
// Validate the whole selection before any file is created. The immutable
// document and selection remain caller-owned; this function performs no I/O.
[[nodiscard]] ii::core::Result<void> validateArtboardExport(
    const iiSharedCanvas::Document &,const std::vector<ArtboardExportSelection> &,
    const ArtboardExportOptions &);
// Synchronous worker operation shared by the GUI, CLI and MCP. The caller
// grants one destination directory and keeps the cancellation flag alive.
// No existing file is replaced; errors retain paths already written.
[[nodiscard]] ArtboardFileResult writeArtboardExports(
    const iiSharedCanvas::Document &,const std::vector<ArtboardExportSelection> &,
    const std::filesystem::path &,const std::shared_ptr<std::atomic_bool> &,
    const ArtboardExportOptions &,const DocumentMediaRead &media = {});
// Window-scoped export coordinator. It owns no OS resource until an explicitly
// injected picker and worker are invoked; a captured document snapshot remains
// immutable and alive until its worker finishes or the service is closed.
class ArtboardExportService final : public std::enable_shared_from_this<ArtboardExportService> {
  public:
    using Picker=std::function<ii::core::Result<void>(ii::gui::FileDialogOptions,ii::gui::FileDialogCompletion)>;
    static std::shared_ptr<ArtboardExportService> create(std::shared_ptr<DocumentSession>,ii::runtime::EventLoop &,CanvasFileModel::Submit);
    ~ArtboardExportService();
    // Replacing a picker retires any pending dialog without publishing files.
    void setPicker(Picker);
    // Captures the selected IDs, frame, and document before opening the picker.
    [[nodiscard]] ii::core::Result<void> exportSelected(std::vector<std::string>,ArtboardExportOptions = {});
    // Captures caller-ordered canvases and their independent image frames
    // before opening the picker. A worker writes numbered files one at a time.
    [[nodiscard]] ii::core::Result<void> exportFrames(std::vector<ArtboardExportSelection>,ArtboardExportOptions = {});
    // Cancel pending work and disconnect completion on the owner thread.
    void close();
    ii::core::Observable<bool> available{false},busy{false};
    ii::core::Observable<std::string> status;
    ii::core::Observable<std::vector<std::string>> written;
  private:
    struct Bridge;
    struct Request;
    ArtboardExportService(std::shared_ptr<DocumentSession>,ii::runtime::EventLoop::Sender,CanvasFileModel::Submit);
    void start();
    void picked(std::uint64_t,Request,ii::core::Result<ii::gui::FileDialogSelection>);
    void deliver();
    void finish(std::string,std::vector<std::string> = {});
    const std::thread::id owner_=std::this_thread::get_id();
    std::shared_ptr<DocumentSession> document_;
    ii::runtime::EventLoop::Sender sender_;
    CanvasFileModel::Submit submit_;
    Picker picker_;
    std::shared_ptr<Bridge> bridge_;
    std::shared_ptr<std::atomic_bool> canceled_;
    ii::runtime::TaskToken wake_;
    ii::core::ObservableSubscription accessObserver_;
    std::uint64_t next_=0,current_=0;
    bool active_=true,dialogPending_=false;
};
} // namespace dreamscapes::native
