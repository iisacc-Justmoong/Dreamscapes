#include "ColorManagerModel.h"
#include "../ViewModels/Native/ViewValue.h"
#include <algorithm>
#include <cmath>

namespace CM=iiColorManager;
namespace {
CM::Rgba nativeColor(const QColor& c) { return {c.redF(),c.greenF(),c.blueF(),c.alphaF()}; }
QColor uiColor(CM::Rgba c) { return QColor::fromRgbF(c.r,c.g,c.b,c.a); }
QString text(std::string_view s) { return QString::fromUtf8(s.data(),qsizetype(s.size())); }
}
QColor ColorManagerModel::color() const { return uiColor(picker_.color()); }
QColor ColorManagerModel::previousColor() const { return uiColor(picker_.previousColor()); }
QString ColorManagerModel::hex() const { return QString::fromStdString(CM::toHex(picker_.color())).mid(1); }
QString ColorManagerModel::modeName() const { return text(CM::modeInfo(picker_.mode())->name); }
QStringList ColorManagerModel::modeNames() const { QStringList out;for(const auto& m:CM::modes())out.push_back(text(m.name));return out; }
QVariantList ColorManagerModel::channels() const { QVariantList out;for(const auto c:CM::modeInfo(picker_.mode())->channels)out.push_back(int(c));return out; }
void ColorManagerModel::changed(bool userEdit) { ++revision_;emit stateChanged();if(userEdit)emit colorEdited(color()); }
void ColorManagerModel::setMode(int value) {
    if(value==mode()||!picker_.setMode(CM::Mode(value)))return;
    ++revision_;emit modeChanged();emit stateChanged();
}
void ColorManagerModel::beginColor(const QColor& value) { if(value.isValid()&&picker_.begin(nativeColor(value)))changed(false); }
bool ColorManagerModel::editColor(const QColor& value) { if(!value.isValid()||!picker_.editColor(nativeColor(value)))return false;changed(true);return true; }
bool ColorManagerModel::editHex(const QString& value) { if(!picker_.editHex(value.toStdString()))return false;changed(true);return true; }
bool ColorManagerModel::editChannel(int c,double value) { if(!picker_.edit(CM::Channel(c),value))return false;changed(true);return true; }
bool ColorManagerModel::editChannelText(int channel, const QString &input) {
    const auto info=CM::channelInfo(CM::Channel(channel));if(!info)return false;
    const dreamscapes::vm::Value field(dreamscapes::vm::Object{{"unit",dreamscapes::vm::Value(std::string(info->unit))}});
    const auto parsed=dreamscapes::vm::parseNumber(field,input.toStdString(),true);
    return parsed.valid && editChannel(channel,dreamscapes::vm::number(parsed.value));
}
double ColorManagerModel::channelValue(int c) const { return picker_.channelValue(CM::Channel(c)); }
QVariantMap ColorManagerModel::channel(int c) const {
    const auto i=CM::channelInfo(CM::Channel(c));if(!i)return {};
    return {{"label",text(i->label)},{"name",text(i->name)},{"unit",text(i->unit)},
        {"minimum",i->minimum},{"maximum",i->maximum},{"step",i->step},{"value",picker_.channelValue(i->channel)}};
}
void ColorManagerModel::accept() { picker_.accept();changed(false); }
void ColorManagerModel::cancel() { picker_.cancel();changed(false); }
bool ColorManagerModel::snapWebSafe() { return editColor(uiColor(CM::nearestWebSafe(picker_.color()))); }
bool ColorManagerModel::editSurface(int field,double x,double y,int c) { if(!picker_.editSurface(CM::Surface(field),x,y,CM::Channel(c)))return false;changed(true);return true; }
