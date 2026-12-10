#pragma once
#include <iiColorManager>
#include <QColor>
#include <QPointer>
#include <QObject>
#include <QStringList>
#include <QVariantMap>

// GUI boundary only. All color calculations and picker geometry live in iiColorManager.
class ColorManagerModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(QColor color READ color WRITE beginColor NOTIFY stateChanged)
    Q_PROPERTY(QColor previousColor READ previousColor NOTIFY stateChanged)
    Q_PROPERTY(QString hex READ hex NOTIFY stateChanged)
    Q_PROPERTY(int revision READ revision NOTIFY stateChanged)
    Q_PROPERTY(int mode READ mode WRITE setMode NOTIFY modeChanged)
    Q_PROPERTY(QString modeName READ modeName NOTIFY modeChanged)
    Q_PROPERTY(QStringList modeNames READ modeNames CONSTANT)
    Q_PROPERTY(QVariantList channels READ channels NOTIFY modeChanged)
    Q_PROPERTY(bool webSafe READ webSafe NOTIFY stateChanged)
    Q_PROPERTY(bool outOfGamut READ outOfGamut NOTIFY stateChanged)
public:
    explicit ColorManagerModel(QObject* parent=nullptr):QObject(parent) {}
    QColor color() const;
    QColor previousColor() const;
    QString hex() const;
    int revision() const { return revision_; }
    int mode() const { return int(picker_.mode()); }
    QString modeName() const;
    QStringList modeNames() const;
    QVariantList channels() const;
    bool webSafe() const { return iiColorManager::isWebSafe(picker_.color()); }
    bool outOfGamut() const { return picker_.outOfGamut(); }
    void setMode(int);
    Q_INVOKABLE void beginColor(const QColor&);
    Q_INVOKABLE bool editColor(const QColor&);
    Q_INVOKABLE bool editHex(const QString&);
    Q_INVOKABLE bool editChannel(int,double);
    Q_INVOKABLE bool editChannelText(int,const QString &);
    Q_INVOKABLE double channelValue(int) const;
    Q_INVOKABLE QVariantMap channel(int) const;
    Q_INVOKABLE void accept();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE bool snapWebSafe();
    bool editSurface(int,double,double,int);
    const iiColorManager::Picker& picker() const { return picker_; }
signals:
    void stateChanged();
    void modeChanged();
    void colorEdited(const QColor& color);
private:
    iiColorManager::Picker picker_;
    int revision_=0;
    void changed(bool userEdit);
};
