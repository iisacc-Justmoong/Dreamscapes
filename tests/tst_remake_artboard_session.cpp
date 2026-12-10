#include "Dreamscapes/Native/NativeDocumentSession.h"
#include "Dreamscapes/Native/NativeRemakeArtboardDraft.h"
#include <Document/CanvasSampling.h>
#include <Serialization/IiscCodec.h>
#include <Validation/Validation.h>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace {
void check(bool value,const char *message) {if (!value) throw std::runtime_error(message);}
void good(ii::core::Result<void> value) {if (!value) throw std::runtime_error(value.error().message);}
template<class T> T take(ii::core::Result<T> value) {
    if (!value) throw std::runtime_error(value.error().message);
    return std::move(*value);
}
}
int main() {
    using namespace dreamscapes::native;
    using namespace iiSharedCanvas;
    try {
        auto session=DocumentSession::create();
        check(!session->selectArtboard("missing"),"An empty session accepted an artboard selection");
        Document document; document.extent={100,100};
        document.artboards={Artboard{"first","Coast",{{0,0},{50,40}}},
                            Artboard{"second","Story",{{60,0},{30,60}}}};
        document.assets.emplace_back(RasterAsset{"pixels",makeRasterLayer(1,1,0xff224466)});
        document.layers.emplace_back(StaticBitmapLayer{{"layer","Artwork"},StaticSource{"pixels"}});
        check(validate(document).ok(),"Artboard fixture is invalid");
        good(session->attach(document,"Example.iisc"));
        check(session->artboards.get().size()==2 && session->selectedArtboard.get()=="first" &&
              session->artboards.get()[0].selected && !session->artboards.get()[1].selected,
              "Artboard order or initial selection was lost");
        const auto revision=session->revision.get();
        good(session->selectArtboard("second"));
        check(session->selectedArtboard.get()=="second" && session->artboards.get()[1].selected &&
              !session->dirty.get() && session->revision.get()==revision,
              "Selecting an artboard changed document content");
        std::optional<ii::core::ErrorCode> wrongThread;
        std::thread worker([&] {auto result=session->selectArtboard("first"); if (!result) wrongThread=result.error().code;});
        worker.join();
        check(wrongThread==ii::core::ErrorCode::wrong_executor && session->selectedArtboard.get()=="second",
              "Artboard selection accepted a different owner thread");
        check(!session->selectArtboard("missing") && session->selectedArtboard.get()=="second",
              "An invalid selection changed the active artboard");
        const auto oldSnapshot=session->snapshot();
        auto draft=makeRemakeArtboard(*oldSnapshot,"Square",20,20,0xffffffffU);
        check(draft && draft->id!="first" && draft->id!="second" && draft->region.origin.x>=100 &&
              draft->region.extent.width==20 && oldSnapshot->artboards.size()==2,
              "Artboard draft did not preserve the document or choose a safe adjacent position");
        check(!makeRemakeArtboard(*oldSnapshot,"Invalid",0,20,0xffffffffU),
              "An invalid artboard size was accepted");
        check(!session->insertArtboard(Artboard{"first","Duplicate",{{120,0},{10,10}}}) &&
              !session->insertArtboard(Artboard{"invalid","Invalid",{{120,0},{0,10}}}) &&
              session->snapshot()==oldSnapshot && session->revision.get()==revision && !session->dirty.get(),
              "A rejected artboard changed the document");
        good(session->insertArtboard(Artboard{"third","Square",{{120,0},{20,20}}}));
        check(session->artboards.get().size()==3 && session->selectedArtboard.get()=="third" &&
              session->dirty.get() && session->revision.get()==revision+1 &&
              oldSnapshot->artboards.size()==2 && session->snapshot()->artboards.size()==3 &&
              session->snapshot()->layers.size()==1 && layerProperties(session->snapshot()->layers[0]).id=="layer",
              "Artboard insertion did not preserve the prior document snapshot");
        check(encodeIisc(*session->snapshot()).ok(),"The edited document could not be serialized");
        const auto beforeRename=session->snapshot();const auto renameRevision=session->revision.get();
        check(!session->renameArtboard("third","") && !session->renameArtboard("missing","Title") &&
              !session->moveArtboard("third",99) && session->snapshot()==beforeRename,
              "Invalid artboard edits modified the document");
        good(session->renameArtboard("third","Square cover"));
        check(session->artboards.get()[2].name=="Square cover" && session->selectedArtboard.get()=="third" &&
              beforeRename->artboards[2].name=="Square" && session->revision.get()==renameRevision+1,
              "Artboard rename lost its selection or changed the previous snapshot");
        good(session->moveArtboard("third",0));
        check(session->artboards.get()[0].token=="third" && session->artboards.get()[0].selected &&
              session->artboards.get()[1].token=="first" && session->snapshot()->layers.size()==1 &&
              session->revision.get()==renameRevision+2 && encodeIisc(*session->snapshot()).ok(),
              "Artboard reordering lost selection, document content or serializability");
        const auto unchanged=session->snapshot();const auto sameRevision=session->revision.get();
        good(session->renameArtboard("third","Square cover"));good(session->moveArtboard("third",0));
        check(session->snapshot()==unchanged && session->revision.get()==sameRevision,
              "Unchanged artboard edits created a document revision");

        // Interleave both artboards and loose artwork so document indices can
        // never accidentally stand in for presentation-row indices.
        Document scoped; scoped.extent={100,100};
        scoped.artboards={Artboard{"first","Coast",{{0,0},{50,40}}},
                          Artboard{"second","Story",{{60,0},{30,60}}}};
        scoped.assets.emplace_back(RasterAsset{"shared",makeRasterLayer(1,1,0xff224466)});
        auto add=[&](const char *id,const char *board) {
            scoped.layers.emplace_back(StaticBitmapLayer{{id,id},StaticSource{"shared"}});
            if (board) layerProperties(scoped.layers.back()).artboardId=board;
        };
        add("b1","second");add("world",nullptr);add("a1","first");add("b2","second");
        check(validate(scoped).ok(),"Scoped layer fixture is invalid");
        auto scopedSession=DocumentSession::create();
        good(scopedSession->attach(scoped,"Scoped.iisc"));
        check(scopedSession->layers.get().size()==1 && scopedSession->layers.get()[0]->id=="a1",
              "Initial layer list included another artboard or loose artwork");
        good(scopedSession->selectLayer("a1"));
        const auto beforeSwitch=scopedSession->snapshot();
        good(scopedSession->selectArtboard("second"));
        check(scopedSession->layers.get().size()==2 && scopedSession->layers.get()[0]->id=="b1" &&
              scopedSession->layers.get()[1]->id=="b2" && scopedSession->selectedLayer.get().empty() &&
              !scopedSession->dirty.get(),"Switching artboards did not project its own layers");
        check(!scopedSession->selectLayer("a1") && !scopedSession->setLayerOpacity("a1",0.5) &&
              !scopedSession->duplicateLayer("a1") && !scopedSession->removeLayer("a1") &&
              !scopedSession->createLayerMask("a1"),
              "The active artboard could modify a layer belonging to another artboard");
        const auto beforeReorder=scopedSession->snapshot();const auto reorderRevision=scopedSession->revision.get();
        check(!scopedSession->moveLayer("a1",0) && !scopedSession->moveLayer("b2",2) &&
              scopedSession->snapshot()==beforeReorder,"A nonlocal or invalid layer reorder was accepted");
        good(scopedSession->moveLayer("b2",0));
        check(scopedSession->layers.get()[0]->id=="b2" && scopedSession->layers.get()[1]->id=="b1" &&
              layerProperties(*findLayer(*scopedSession->document(),"a1")).artboardId==std::optional<std::string>{"first"} &&
              layerProperties(beforeReorder->layers[0]).id=="b1" && scopedSession->revision.get()==reorderRevision+1,
              "Reordering selected artboard layers damaged another board or a snapshot");
        good(scopedSession->moveLayer("b2",1));
        const auto restoredOrder=scopedSession->snapshot();const auto restoredRevision=scopedSession->revision.get();
        good(scopedSession->moveLayer("b2",1));
        check(scopedSession->snapshot()==restoredOrder && scopedSession->revision.get()==restoredRevision,
              "A no-op layer reorder changed the document");
        good(scopedSession->selectLayer("b1"));
        const auto copied=take(scopedSession->duplicateLayer("b1"));
        check(scopedSession->layers.get().size()==3 && scopedSession->layers.get()[1]->id==copied &&
              layerProperties(*findLayer(*scopedSession->snapshot(),copied)).artboardId==std::optional<std::string>{"second"},
              "Duplicating an interleaved artboard layer misplaced its row or ownership");
        good(scopedSession->removeLayer(copied));
        check(scopedSession->layers.get().size()==2 && scopedSession->layers.get()[0]->id=="b1" &&
              scopedSession->layers.get()[1]->id=="b2", "Removing an artboard layer used a document index as a row index");
        const auto created=take(scopedSession->createLayer(LayerKind::StaticBitmap));
        const auto *createdLayer=findLayer(*scopedSession->snapshot(),created);
        check(createdLayer && layerProperties(*createdLayer).artboardId==std::optional<std::string>{"second"},
              "A new layer was not assigned to the selected artboard");
        const auto *createdBitmap=std::get_if<StaticBitmapLayer>(createdLayer);
        const auto *createdAsset=createdBitmap?findRasterAsset(*scopedSession->snapshot(),createdBitmap->content.assetId):nullptr;
        check(createdAsset && createdAsset->pixels.width==30 && createdAsset->pixels.height==60,
              "A new bitmap did not use its artboard dimensions");
        VectorPath shape;shape.commands={MoveTo{{62,4}},LineTo{{68,4}},LineTo{{68,8}},ClosePath{}};
        shape.fill=SolidPaint{0xffffffffU};
        const auto drawing=take(scopedSession->insertVectorDrawing("Shape",{shape}));
        const auto *drawn=findLayer(*scopedSession->snapshot(),drawing);
        check(drawn && layerProperties(*drawn).artboardId==std::optional<std::string>{"second"} &&
              layerProperties(*drawn).transform.translationX==1 &&
              layerProperties(*drawn).transform.translationY==3,
              "A document-space drawing was not placed in artboard-local coordinates");
        good(scopedSession->selectArtboard("first"));
        check(scopedSession->layers.get().size()==1 && scopedSession->layers.get()[0]->id=="a1" &&
              beforeSwitch->layers.size()==4 && findLayer(*scopedSession->snapshot(),"world") &&
              validate(*scopedSession->snapshot()).ok(),"Edits damaged unrelated layers or prior snapshots");
        const auto capturedGeneration=scopedSession->documentGeneration.get();
        const auto beforeResult=scopedSession->snapshot();const auto selected=scopedSession->selectedLayer.get();
        check(!scopedSession->insertGeneratedImage(capturedGeneration,"second",makeRasterLayer(2,2,0xffaa5500),"Result") &&
              !scopedSession->insertGeneratedImage(capturedGeneration,"missing",makeRasterLayer(30,60,0xffaa5500),"Result") &&
              scopedSession->snapshot()==beforeResult,"Invalid generation output changed the document");
        const auto result=take(scopedSession->insertGeneratedImage(capturedGeneration,"second",makeRasterLayer(30,60,0xffaa5500),"Result"));
        const auto *resultLayer=findLayer(*scopedSession->snapshot(),result);
        check(resultLayer && layerProperties(*resultLayer).artboardId==std::optional<std::string>{"second"} &&
              scopedSession->selectedArtboard.get()=="first" && scopedSession->selectedLayer.get()==selected &&
              scopedSession->layers.get().size()==1 && beforeResult->layers.size()+1==scopedSession->snapshot()->layers.size() &&
              validate(*scopedSession->snapshot()).ok(),"A generated image was applied to the wrong artboard or disturbed current edits");
        good(scopedSession->attach(scoped,"Replacement.iisc"));
        const auto replacement=scopedSession->snapshot();
        check(!scopedSession->insertGeneratedImage(capturedGeneration,"second",makeRasterLayer(30,60,0xffaa5500),"Result") &&
              scopedSession->snapshot()==replacement,"A stale generation target changed a replacement document");
        const auto beforeProperties=scopedSession->snapshot();const auto propertyRevision=scopedSession->revision.get();
        check(!scopedSession->setArtboardProperties("first",ArtboardPropertiesPatch{.region=CanvasRegion{{4,5},{0,25}}}) &&
              scopedSession->snapshot()==beforeProperties,"An invalid artboard region modified the document");
        good(scopedSession->setArtboardProperties("first",ArtboardPropertiesPatch{
            .region=CanvasRegion{{7,8},{35,25}},.backgroundArgb=0x80402010,.visible=false}));
        const auto *editedBoard=findArtboard(*scopedSession->snapshot(),"first");
        check(editedBoard && editedBoard->region==CanvasRegion{{7,8},{35,25}} && editedBoard->backgroundArgb==0x80402010 &&
              !editedBoard->visible && scopedSession->selectedArtboard.get()=="first" &&
              scopedSession->snapshot()->layers.size()==beforeProperties->layers.size() &&
              findArtboard(*beforeProperties,"first")->region==CanvasRegion{{0,0},{50,40}} &&
              findArtboard(*scopedSession->snapshot(),"second")->region==CanvasRegion{{60,0},{30,60}} &&
              scopedSession->revision.get()==propertyRevision+1 && validate(*scopedSession->snapshot()).ok(),
              "Artboard properties changed another board, layers or a prior snapshot");
        const auto noChange=scopedSession->snapshot();const auto noChangeRevision=scopedSession->revision.get();
        good(scopedSession->setArtboardProperties("first",ArtboardPropertiesPatch{
            .region=CanvasRegion{{7,8},{35,25}},.backgroundArgb=0x80402010,.visible=false}));
        check(scopedSession->snapshot()==noChange && scopedSession->revision.get()==noChangeRevision,
              "Unchanged artboard properties created a revision");
        auto reentrant=DocumentSession::create();good(reentrant->attach(scoped,"Original.iisc"));
        Document nextDocument;nextDocument.extent={10,10};
        nextDocument.artboards={Artboard{"next","Replacement",{{0,0},{10,10}}}};
        bool replaced=false;
        auto replacementObserver=reentrant->visualRevision.observe([&](auto,std::uint64_t){
            if(!replaced){replaced=true;good(reentrant->attach(nextDocument,"Replacement.iisc"));}
        });
        check(!reentrant->setArtboardProperties("first",ArtboardPropertiesPatch{.visible=false}) &&
              replaced && reentrant->snapshot()->artboards.front().id=="next" &&
              reentrant->artboards.get().size()==1 && reentrant->artboards.get().front().token=="next",
              "A reentrant document replacement published stale artboard rows");
    } catch (const std::exception &error) {std::cerr<<error.what()<<'\n'; return 1;}
}
