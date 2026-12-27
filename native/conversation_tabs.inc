// Only the visible portion of the strip is laid out. No per-tab transcripts or timers.
class ConversationTabs final : public QWidget {
public:
    struct Entry {
        QString title,status,tooltip;
        bool closable=true;
    };
    std::function<void(int)> onActivate,onClose;
    std::function<void()> onReopen;

private:
    class Tab final : public QPushButton {
        ConversationTabs *owner;
        const int index;
        QToolButton *closeButton=nullptr;
        QString status,tipSource;
        bool dark=false,paired=false,canClose=false,hovered=false,middleDown=false;

        bool running()const{return status=="running" || status=="sending" || status=="applying";}
        int inset()const{return width()<122?5:9;}
        int reserved()const{return canClose || running() || status=="queued" || status=="waiting" || status=="done" || status=="failed"?23:inset();}
        QFont titleFont()const{
            QFont f=font();
            f.setFamilies({"Microsoft YaHei UI","Segoe UI"});
            f.setPixelSize(width()<122?13:14);
            f.setWeight(isChecked()?QFont::DemiBold:QFont::Normal);
            return f;
        }
        void refreshClose(){
            // Swap the status glyph for the close affordance without moving the text.
            closeButton->setVisible(canClose && hovered && isEnabled() && !isDown());
            update();
        }
        void requestClose(){
            if(canClose && isEnabled() && !isHidden() && owner->onClose)owner->onClose(index);
        }
        void nextCheckState()override{} // Only change selection once the controller accepts the switch.
        void changeEvent(QEvent *e)override{
            QPushButton::changeEvent(e);
            if(e->type()==QEvent::EnabledChange && closeButton)refreshClose();
        }
        void enterEvent(QEnterEvent *e)override{QPushButton::enterEvent(e);hovered=true;refreshClose();}
        void leaveEvent(QEvent *e)override{QPushButton::leaveEvent(e);hovered=false;refreshClose();}
        void resizeEvent(QResizeEvent *e)override{
            QPushButton::resizeEvent(e);
            closeButton->move(qMax(0,width()-22),(height()-20)/2);
        }
        void mousePressEvent(QMouseEvent *e)override{
            if(e->button()==Qt::MiddleButton){middleDown=canClose;e->accept();return;}
            QPushButton::mousePressEvent(e);
        }
        void mouseReleaseEvent(QMouseEvent *e)override{
            if(e->button()==Qt::MiddleButton){
                e->accept();
                if(std::exchange(middleDown,false) && rect().contains(e->position().toPoint()))requestClose();
                return;
            }
            QPushButton::mouseReleaseEvent(e);
        }
        void contextMenuEvent(QContextMenuEvent *e)override{
            auto *menu=owner->newMenu();
            menu->addAction(isChecked()?"选择已有对话":"切换到此对话",this,[this]{if(!isHidden())click();});
            menu->addAction("关闭标签",this,[this]{requestClose();})->setEnabled(canClose);
            owner->appendReopen(menu);
            menu->popup(e->reason()==QContextMenuEvent::Keyboard?mapToGlobal(rect().bottomLeft()):e->globalPos());
            e->accept();
        }
        void keyPressEvent(QKeyEvent *e)override{
            if(e->modifiers()==Qt::NoModifier){
                const int key=e->key();
                if(key==Qt::Key_Return || key==Qt::Key_Enter){e->accept();if(!e->isAutoRepeat())click();return;}
                if(key==Qt::Key_Delete){e->accept();if(!e->isAutoRepeat())requestClose();return;}
                if(key==Qt::Key_Down){e->accept();owner->showList();return;}
                if(paired && (key==Qt::Key_Left || key==Qt::Key_Right || key==Qt::Key_Home || key==Qt::Key_End)){
                    e->accept();
                    const int last=int(owner->tabs.size())-1;
                    const int target=key==Qt::Key_Home?0:key==Qt::Key_End?last:
                        (index+(key==Qt::Key_Right?1:last))%(last+1);
                    owner->focusTab(target);
                    return;
                }
            }
            QPushButton::keyPressEvent(e);
        }
        void paintEvent(QPaintEvent *)override{
            QPainter p(this);
            p.setRenderHint(QPainter::Antialiasing);
            const QColor accent(dark?"#99BBFF":"#255CB5"),muted(dark?"#BAC5D5":"#5B687D");
            const QColor ink(dark?"#EAF0F8":"#1B1B1B"),rule(dark?"#454F5F":"#DDE3EC");
            if(hovered && isEnabled()){
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(dark?"#29313C":"#F3F5F8"));
                p.drawRoundedRect(rect().adjusted(1,1,-2,-3),6,6);
            }
            if(paired && index<owner->lastVisible)p.fillRect(width()-1,8,1,height()-16,rule);
            if(paired && isChecked())p.fillRect(inset(),height()-2,width()-2*inset(),2,accent);
            if(hasFocus() && testAttribute(Qt::WA_KeyboardFocusChange)){
                p.setBrush(Qt::NoBrush);p.setPen(accent);
                p.drawRoundedRect(rect().adjusted(1,1,-2,-3),6,6);
            }
            p.setFont(titleFont());
            p.setPen(isChecked()?ink:muted);
            p.drawText(rect().adjusted(inset(),0,-reserved(),-1),
                       Qt::AlignLeft|Qt::AlignVCenter|Qt::TextSingleLine,caption());
            if(!closeButton->isHidden())return;
            p.translate(width()-12,height()/2);
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(accent,1.7,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
            if(running()){
                p.setPen(QPen(rule,1.7));p.drawEllipse(QPointF(),5,5);
                p.setPen(QPen(accent,1.7,Qt::SolidLine,Qt::RoundCap));
                p.drawArc(QRectF(-5,-5,10,10),45*16,-245*16);
            }else if(status=="queued"){
                p.setPen(QPen(muted,1.5,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
                p.drawEllipse(QPointF(),5.5,5.5);p.drawLine(0,-3,0,0);p.drawLine(0,0,3,1);
            }else if(status=="waiting"){
                p.setPen(accent);
                auto f=titleFont();f.setPixelSize(14);f.setBold(true);p.setFont(f);
                p.drawText(QRect(-8,-10,16,20),Qt::AlignCenter,"?");
            }else if(status=="done"){
                p.drawPolyline(QPolygonF({{-5,0},{-1.5,3.5},{5,-4}}));
            }else if(status=="failed"){
                p.setPen(QPen(QColor(dark?"#FFB0A9":"#A43332"),1.6,Qt::SolidLine,Qt::RoundCap));
                p.drawEllipse(QPointF(),6,6);p.drawLine(0,-3,0,0);p.drawPoint(0,3);
            }
        }
    public:
        Tab(ConversationTabs *parent,int i):QPushButton(parent),owner(parent),index(i){
            setObjectName(QString("codexConversationTab%1").arg(i));
            setAutoDefault(false);setCheckable(true);setFocusPolicy(Qt::StrongFocus);
            setCursor(Qt::PointingHandCursor);setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Expanding);
            closeButton=new QToolButton(this);
            closeButton->setObjectName("codexCloseConversationTab");
            closeButton->setFixedSize(20,20);closeButton->setIconSize(QSize(17,17));
            closeButton->setFocusPolicy(Qt::NoFocus);closeButton->setToolTip("关闭标签，保留对话和草稿");
            closeButton->setStyleSheet("QToolButton{background:transparent;border:0;border-radius:5px;}"
                                       "QToolButton:hover{background:rgba(128,137,154,40);}");
            closeButton->hide();
            connect(closeButton,&QToolButton::clicked,this,[this]{requestClose();});
            connect(this,&QPushButton::clicked,this,[this]{if(owner->onActivate)owner->onActivate(index);});
        }
        QString caption()const{
            return QFontMetrics(titleFont()).elidedText(text(),Qt::ElideRight,qMax(0,width()-inset()-reserved()));
        }
        QString stateLabel()const{
            return running()?"处理中":status=="queued"?"排队中":status=="waiting"?"等你回复":
                   status=="done"?"已完成":status=="failed"?"需要处理":"";
        }
        void hideTab(){
            hovered=false;middleDown=false;
            closeButton->hide();hide();
        }
        void configure(const Entry &entry,bool selected,bool pair,bool night){
            const QString name=entry.title.isEmpty()?QString("新对话"):entry.title.simplified();
            const bool changed=status!=entry.status || text()!=name || selected!=isChecked() ||
                               pair!=paired || night!=dark;
            if(night!=dark || closeButton->icon().isNull())
                closeButton->setIcon(sidebarGlyph(SidebarGlyph::Remove,QColor(night?"#BAC5D5":"#5B687D")));
            status=entry.status;paired=pair;dark=night;
            const bool closable=entry.closable;
            const auto title=entry.tooltip.isEmpty()?name:entry.tooltip;
            if(!changed && canClose==closable && title==tipSource)return;
            tipSource=title;
            if(changed || canClose!=closable){
                canClose=closable;middleDown=false;
                setText(name);
                // An ampersand in a paper title must not bind a TeXstudio shortcut.
                if(name.contains('&'))setShortcut(QKeySequence());
                setChecked(selected);setAccessibleName(name);
                closeButton->setAccessibleName("关闭标签 "+name);
                refreshClose();
            }
            const auto state=stateLabel();
            closeButton->setToolTip(running()?"关闭标签，任务继续在后台运行":"关闭标签，保留对话和草稿");
            const QString help=(selected?QString("选择已有对话"):QString("切换到此对话"))+
                               (canClose?" · 中键或 Delete 关闭标签":"");
            const QString description=(state.isEmpty()?QString():state+"\n")+help;
            if(accessibleDescription()!=description)setAccessibleDescription(description);
            const auto tip=Qt::convertFromPlainText(tipSource+"\n"+description);
            if(toolTip()!=tip)setToolTip(tip);
        }
    };
    QList<Tab*> tabs;
    QToolButton *overflow=nullptr;
    QPointer<QMenu> popup;
    int current=0,firstVisible=0,lastVisible=-1,wheelDelta=0;
    QMenu *newMenu(){
        if(popup)popup->close();
        popup=new QMenu(this);
        popup->setAttribute(Qt::WA_DeleteOnClose);
        return popup;
    }
    void appendReopen(QMenu *menu){
        if(!onReopen)return;
        menu->addSeparator();
        menu->addAction("重新打开上次关闭的标签",this,[this]{if(isEnabled() && onReopen)onReopen();});
    }
    void showList(){
        if(tabs.isEmpty() || !isEnabled())return;
        auto *menu=newMenu();
        menu->setToolTipsVisible(true);
        QAction *selected=nullptr;
        for(int i=0;i<tabs.size();++i){
            Tab *tab=tabs[i];
            const auto state=tab->stateLabel();
            auto name=menu->fontMetrics().elidedText(tab->text(),Qt::ElideRight,300);
            auto *action=menu->addAction(QString("%1.  ").arg(i+1)+name.replace(QStringLiteral("&"),QStringLiteral("&&"))+
                                         (state.isEmpty()?QString():"    · "+state));
            action->setCheckable(true);
            action->setChecked(i==current);
            action->setToolTip(tab->toolTip());
            if(i==current)selected=action;
            connect(action,&QAction::triggered,this,[this,i]{focusTab(i);});
        }
        appendReopen(menu);
        menu->setActiveAction(selected);
        menu->popup(mapToGlobal(QPoint(qMax(0,width()-menu->sizeHint().width()),height())));
    }
    void focusTab(int index){
        if(!isEnabled() || index<0 || index>=tabs.size())return;
        if(index==current)arrange(true);
        if(index<tabs.size() && !tabs[index]->isChecked())tabs[index]->click();
        if(index<tabs.size() && !tabs[index]->isHidden())tabs[index]->setFocus(Qt::TabFocusReason);
    }
    void arrange(bool reveal){
        if(tabs.isEmpty())return;
        const int n=int(tabs.size());
        const bool crowded=n>1 && n>qMax(1,width()/86);
        const int arrow=crowded?28:0;
        const int room=qMax(0,width()-arrow);
        const int count=crowded?qMin(n-1,qMax(1,room/76)):n;
        firstVisible=qBound(0,firstVisible,n-count);
        if(reveal)firstVisible=qBound(qMax(0,current-count+1),firstVisible,qMin(current,n-count));
        lastVisible=firstVisible+count-1;
        for(int i=0;i<n;++i){
            auto *tab=tabs[i];
            if(i<firstVisible || i>lastVisible){
                if(!tab->isHidden())tab->hideTab();
                continue;
            }
            const int j=i-firstVisible,left=room*j/count,right=room*(j+1)/count;
            tab->setGeometry(left,0,right-left,height());
            tab->show();tab->update();
        }
        overflow->setGeometry(room,(height()-28)/2,arrow,28);
        overflow->setVisible(crowded);
        if(crowded)overflow->setToolTip(QString("全部 %1 个标签 · 滚轮可浏览").arg(n));
    }
    void resizeEvent(QResizeEvent *e)override{
        QWidget::resizeEvent(e);
        arrange(true);
    }
    void wheelEvent(QWheelEvent *e)override{
        if(overflow->isHidden() || !isEnabled()){e->ignore();return;}
        const bool pixels=!e->pixelDelta().isNull();
        const auto d=pixels?e->pixelDelta():e->angleDelta();
        const int threshold=pixels?56:120;
        wheelDelta+=qAbs(d.x())>qAbs(d.y())?d.x():d.y();
        const int step=wheelDelta/threshold;
        wheelDelta%=threshold;
        if(step){firstVisible-=step;arrange(false);}
        e->accept();
    }
public:
    explicit ConversationTabs(QWidget *parent=nullptr):QWidget(parent){
        setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);setMinimumWidth(0);setFixedHeight(32);
        overflow=new QToolButton(this);
        overflow->setObjectName("codexTabOverflow");
        overflow->setAutoRaise(true);
        overflow->setAccessibleName("全部对话标签");
        overflow->setFocusPolicy(Qt::StrongFocus);
        overflow->setCursor(Qt::PointingHandCursor);
        overflow->setText("…");
        overflow->hide();
        connect(overflow,&QToolButton::clicked,this,[this]{showList();});
        setTabs({Entry{}},0,false);
    }
    void setTabs(const QList<Entry> &entries,int active,bool dark){
        const int n=qMax(1,int(entries.size()));
        const bool reveal=n!=tabs.size() || current!=active;
        if(reveal && popup)popup->close();
        current=qBound(0,active,n-1);
        while(tabs.size()>n){
            auto *tab=tabs.takeLast();tab->hideTab();
            tab->setObjectName(QString());tab->deleteLater();
        }
        while(tabs.size()<n){
            auto *tab=new Tab(this,int(tabs.size()));
            tabs.append(tab);
            if(tabs.size()>1)QWidget::setTabOrder(tabs.at(tabs.size()-2),tab);
            QWidget::setTabOrder(tab,overflow);
        }
        for(int i=0;i<n;++i)tabs[i]->configure(entries.value(i),current==i,n>1,dark);
        if(reveal)arrange(true);
        if(toolTip()!=tabs[current]->toolTip())setToolTip(tabs[current]->toolTip());
    }
    QString text()const{return tabs[current]->caption();}
};
