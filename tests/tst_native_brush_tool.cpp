#include "Dreamscapes/Views/Editor/NativeBrushTool.h"
#include <iiGUI>
#include <iostream>
#include <stdexcept>
#include <vector>

class ManualExecutor final : public iiSharedCanvas::FrameRenderExecutor {
  public:
    void post(std::function<void()> task) override {tasks.push_back(std::move(task));}
    std::size_t maxConcurrency() const noexcept override {return 1;}
    std::vector<std::function<void()>> tasks;
};
void check(bool value,const char *message) {if (!value) throw std::runtime_error(message);}
void good(ii::core::Result<void> value) {if (!value) throw std::runtime_error(value.error().message);}
template<class T> T take(ii::core::Result<T> value) {if (!value) throw std::runtime_error(value.error().message);return std::move(*value);}
ii::gui::WidgetInput pointer(ii::gui::WidgetInputKind kind,double x,double y,double time) {
    ii::gui::WidgetInput input;input.kind=kind;input.local_position=ii::gui::WidgetPoint{x,y};
    input.device_id=7;input.buttons=kind==ii::gui::WidgetInputKind::pointer_up?0:1;
    input.pressure=1;input.timestamp=time;return input;
}
int main() {
    try {
        using namespace dreamscapes;using namespace iiSharedCanvas;
        Document canvas;canvas.extent={16,16};canvas.timeline.frameCount=2;
        canvas.assets.emplace_back(RasterAsset{"pixels",makeRasterLayer(16,16,0)});
        LayerProperties properties{"paint","Paint"};properties.transform.translationX=2;properties.transform.translationY=1;
        canvas.layers.emplace_back(StaticBitmapLayer{properties,StaticSource{"pixels"}});
        canvas.layers.emplace_back(StaticBitmapLayer{{"other","Other"},StaticSource{"pixels"}});
        auto document=native::DocumentSession::create();good(document->attach(canvas,"brush.iisc"));good(document->selectLayer("paint"));
        ii::runtime::EventLoop loop;auto worker=std::make_shared<ManualExecutor>();
        auto model=editor::BrushToolModel::create(document,loop,worker);
        model->setViewport(160,160);model->setVisible(true);
        model->setFrame(take(ii::gui::rgba_image(16,16,std::vector<std::uint8_t>(16*16*4,0))));
        BitmapBrush brush;brush.argb=0xffff0000;brush.size=4;good(model->setBrush(brush));
        check(model->colorText.get()=="#FF0000","brush color was not reflected in the panel");
        check(model->available.get(),"brush did not recognize the selected bitmap");
        auto drain=[&] {for (int count=0;!worker->tasks.empty();++count) {
            if (count>100) throw std::runtime_error("brush worker did not settle");
            auto task=std::move(worker->tasks.front());worker->tasks.erase(worker->tasks.begin());task();(void)loop.poll();
        }};
        const auto original=document->snapshot();
        check(take(model->input(pointer(ii::gui::WidgetInputKind::pointer_down,60,50,1))) && model->busy.get(),
              "brush did not capture the press");
        drain();
        check(model->previewImage.get() && document->snapshot()==original && !document->dirty.get(),
              "brush preview was not isolated from the document");
        check(take(model->input(pointer(ii::gui::WidgetInputKind::pointer_move,100,50,2))),"brush move was not captured");drain();
        check(take(model->input(pointer(ii::gui::WidgetInputKind::pointer_up,120,50,3))),"brush release was not captured");drain();
        const auto *layer=findStaticBitmapLayer(*document->document(),"paint");
        const auto *paint=layer?findRasterAsset(*document->document(),layer->content.assetId):nullptr;
        check(document->snapshot()!=original && document->dirty.get() && paint && paint->pixels.pixels[4*16+4]!=0 &&
              findRasterAsset(*document->document(),"pixels")->pixels.pixels[4*16+4]==0,
              "brush input did not map through the layer transform or preserve the shared asset");
        good(document->undo());
        const auto *undone=findStaticBitmapLayer(*document->document(),"paint");
        check(undone && findRasterAsset(*document->document(),undone->content.assetId)->pixels.pixels[4*16+4]==0 &&
              !document->dirty.get(),"undo did not restore the original brush pixels and clean state");
        good(document->redo());
        const auto *redone=findStaticBitmapLayer(*document->document(),"paint");
        check(redone && findRasterAsset(*document->document(),redone->content.assetId)->pixels.pixels[4*16+4]!=0 &&
              document->dirty.get(),"redo did not restore the brush stroke");
        model->acknowledgeFrame();
        check(!model->busy.get() && !model->previewImage.get(),"completed preview was not retired after the new frame");
        // Erasing is a real bitmap edit, not merely a different toolbar icon.
        // The prior asset remains immutable and the stroke participates in history.
        const auto painted=document->snapshot();
        const auto *paintedLayer=findStaticBitmapLayer(*painted,"paint");
        const auto paintedPixel=findRasterAsset(*painted,paintedLayer->content.assetId)->pixels.pixels[4*16+4];
        brush.eraser=true;good(model->setBrush(brush));
        check(model->eraser.get(),"eraser mode was not exposed to the editor");
        check(take(model->input(pointer(ii::gui::WidgetInputKind::pointer_down,60,50,4))),"eraser press failed");drain();
        check(document->snapshot()==painted,"eraser preview changed the document before release");
        check(take(model->input(pointer(ii::gui::WidgetInputKind::pointer_up,60,50,5))),"eraser release failed");drain();
        const auto *erasedLayer=findStaticBitmapLayer(*document->document(),"paint");
        const auto *erased=erasedLayer?findRasterAsset(*document->document(),erasedLayer->content.assetId):nullptr;
        check(erased && (erased->pixels.pixels[4*16+4]>>24)<(paintedPixel>>24),
              "eraser did not reduce the selected bitmap's alpha");
        good(document->undo());
        const auto *restoredLayer=findStaticBitmapLayer(*document->document(),"paint");
        check(restoredLayer && findRasterAsset(*document->document(),restoredLayer->content.assetId)->pixels.pixels[4*16+4]==paintedPixel,
              "undo did not restore the erased pixels");
        model->acknowledgeFrame();brush.eraser=false;good(model->setBrush(brush));
        check(!model->eraser.get(),"returning to brush retained eraser mode");
        const auto current=document->snapshot();
        check(take(model->input(pointer(ii::gui::WidgetInputKind::pointer_down,60,70,4))),"second brush press failed");
        good(document->selectLayer("other"));drain();
        check(document->snapshot()==current && !model->previewImage.get() && !model->busy.get(),
              "selection change allowed stale brush work to commit");
        model->close();

        Document boards;boards.extent={100,50};
        boards.artboards={Artboard{"first","First",{{0,0},{50,40}}},Artboard{"second","Second",{{60,0},{30,40}}}};
        auto boardDocument=native::DocumentSession::create();good(boardDocument->attach(boards,"Boards.iisc"));
        good(boardDocument->selectArtboard("second"));
        const auto boardLayer=take(boardDocument->createLayer(LayerKind::StaticBitmap));
        auto boardWorker=std::make_shared<ManualExecutor>();
        auto boardBrush=editor::BrushToolModel::create(boardDocument,loop,boardWorker);
        boardBrush->setViewport(200,100);boardBrush->setVisible(true);
        boardBrush->setFrame(take(ii::gui::rgba_image(100,50,std::vector<std::uint8_t>(100*50*4,0))));
        brush.size=4;good(boardBrush->setBrush(brush));
        auto drainBoard=[&]{for(int count=0;!boardWorker->tasks.empty();++count){
            if(count>100)throw std::runtime_error("artboard brush worker did not settle");
            auto task=std::move(boardWorker->tasks.front());boardWorker->tasks.erase(boardWorker->tasks.begin());task();(void)loop.poll();
        }};
        check(take(boardBrush->input(pointer(ii::gui::WidgetInputKind::pointer_down,130,10,1))),"artboard brush did not start");drainBoard();
        check(take(boardBrush->input(pointer(ii::gui::WidgetInputKind::pointer_up,132,10,2))),"artboard brush did not finish");drainBoard();
        const auto *boardBitmap=findStaticBitmapLayer(*boardDocument->document(),boardLayer);
        const auto *boardPixels=boardBitmap?findRasterAsset(*boardDocument->document(),boardBitmap->content.assetId):nullptr;
        check(boardPixels && boardPixels->pixels.width==30 && boardPixels->pixels.pixels[5*30+5]!=0,
              "Brush world coordinates were not mapped into the selected artboard");
        boardBrush->close();
    } catch (const std::exception &error) {std::cerr<<error.what()<<'\n';return 1;}
}
