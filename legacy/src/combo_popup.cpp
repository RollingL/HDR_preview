#include "combo_popup.h"
#include <QAbstractItemView>
#include <QComboBox>
#include <QEvent>
#include <QFrame>
#include <QLayout>
#include <QPainterPath>
#include <QPointer>
#include <QRegion>
#include <QTimer>
#include <QVariant>
#include <QWidget>

namespace hdr {
namespace {
constexpr qreal popupRadius=6.0; // Matches the single QAbstractItemView QSS border.
class PopupSurface final : public QObject {
public:
    explicit PopupSurface(QWidget *window):QObject(window),window_(window){
        window_->installEventFilter(this);
        prepare();clip();
    }
protected:
    bool eventFilter(QObject *,QEvent *event)override {
        switch(event->type()){
        case QEvent::Show:
        case QEvent::Resize:
        case QEvent::StyleChange:
        case QEvent::ScreenChangeInternal:
            clip();scheduleClip();break;
        case QEvent::Hide:
            // Setting flags on a visible Qt::Popup would close it. If setup was
            // first requested while open, finish that part after the normal hide.
            scheduleClip();break;
        default:break;
        }
        return false;
    }
private:
    QPointer<QWidget> window_;
    bool pending_=false;
    void prepare(){
        if(!window_)return;
        if(!window_->isVisible()){
            const auto flags=window_->windowFlags()|Qt::FramelessWindowHint|Qt::NoDropShadowWindowHint;
            if(window_->windowFlags()!=flags)window_->setWindowFlags(flags);
            window_->setAttribute(Qt::WA_TranslucentBackground,true);
        }
        if(auto *frame=qobject_cast<QFrame*>(window_.data())){
            if(frame->frameShape()!=QFrame::NoFrame)frame->setFrameShape(QFrame::NoFrame);
        }
        window_->setAutoFillBackground(false);
        window_->setContentsMargins(0,0,0,0);
        if(auto *layout=window_->layout())layout->setContentsMargins(0,0,0,0);
    }
    void clip(){
        if(!window_||window_->size().isEmpty())return;
        QPainterPath shape;
        // The view's QSS paints the antialiased surface. This window mask also
        // excludes the far corners on platforms that paint an opaque popup base.
        shape.addRoundedRect(QRectF(window_->rect()).adjusted(-.5,-.5,.5,.5),popupRadius,popupRadius);
        const QRegion mask(shape.toFillPolygon().toPolygon());
        if(window_->mask()!=mask)window_->setMask(mask);
    }
    void scheduleClip(){
        if(pending_)return;
        pending_=true;
        QTimer::singleShot(0,this,[this]{
            pending_=false;prepare();clip();
        });
        // Qt's private popup may update its own style mask during resize/show.
        // Reapply after that handler without consuming any keyboard/mouse event.
    }
};
}
void setupComboPopup(QComboBox *combo){
    if(!combo)return;
    auto *view=combo->view();auto *window=view->window();
    if(!window||window==combo->window()||!window->isWindow())return;
    if(window->property("hdrRoundedComboPopup").toBool())return;
    window->setProperty("hdrRoundedComboPopup",true);
    window->setObjectName(QStringLiteral("hdrComboPopupContainer"));
    // Scope the override to the outer QFrame. Item view and items retain the
    // shared theme's border, padding, selection, hover and disabled rules.
    window->setStyleSheet(QStringLiteral("QFrame#hdrComboPopupContainer { border: none; background: transparent; }"));
    new PopupSurface(window);
}
}
