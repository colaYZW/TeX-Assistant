class ContextUsageRing : public QWidget {
public:
    explicit ContextUsageRing(QWidget *parent):QWidget(parent){
        setObjectName("codexContextUsage");
        setFixedSize(18,29);
        updateDescription();
    }
    void setUsage(qint64 used,qint64 window){
        if(used<0 || window<=0){used=-1;window=0;}
        else used=qMin(used,window);
        if(used==usedTokens && window==contextWindow)return;
        usedTokens=used;
        contextWindow=window;
        updateDescription();
        update();
    }
    void setColors(const QColor &fill,const QColor &outline){
        accent=fill;
        track=outline;
        update();
    }
    bool hasUsage()const{return contextWindow>0;}
    qint64 used()const{return usedTokens;}
    qint64 capacity()const{return contextWindow;}
    int percent()const{return hasUsage()?qRound(fraction()*100):-1;}
protected:
    void paintEvent(QPaintEvent *)override{
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF circle((width()-12)/2.0,(height()-12)/2.0,12,12);
        painter.setPen(QPen(track,1.7));
        painter.drawEllipse(circle);
        if(hasUsage() && usedTokens>0){
            painter.setPen(QPen(accent,1.9,Qt::SolidLine,Qt::RoundCap));
            painter.drawArc(circle,90*16,-qRound(fraction()*360*16));
        }
    }
private:
    double fraction()const{return double(usedTokens)/double(contextWindow);}
    static QString compact(qint64 count){
        if(count<1000)return QString::number(count);
        return QString::number(qRound64(double(count)/1000))+"k";
    }
    void updateDescription(){
        const QString label=hasUsage()
            ?QString("上下文窗口 · %1% 已用\n已用 %2 标记，共 %3").arg(percent()).arg(compact(usedTokens),compact(contextWindow))
            :QString("暂无用量数据");
        setToolTip(label);
        setAccessibleName(label);
    }
    qint64 usedTokens=-1,contextWindow=0;
    QColor accent{"#2456A6"},track{"#BCC5D0"};
};

class EffortSlider : public QSlider {
public:
    explicit EffortSlider(QWidget *parent):QSlider(Qt::Horizontal,parent){
        setFixedHeight(34);
        setSingleStep(1);
        setPageStep(1);
        setFocusPolicy(Qt::StrongFocus);
        setCursor(Qt::PointingHandCursor);
    }
    void setLevels(const QStringList &labels,int selected){
        const QSignalBlocker block(this);
        levels=labels;
        setRange(selected<0?-1:0,qMax(0,int(levels.size())-1));
        setValue(selected);
        setVisible(levels.size()>1);
        setAccessibleName(selected<0?QString("推理强度，当前值未确认"):"推理强度 · "+levels.value(selected));
        update();
    }
    void setColors(const QColor &accent,const QColor &muted,const QColor &rule,const QColor &canvas){
        ink=accent;
        secondary=muted;
        track=rule;
        surface=canvas;
        update();
    }
    int positionFor(int index)const{
        return edge+QStyle::sliderPositionFromValue(0,int(levels.size())-1,index,span());
    }
protected:
    void paintEvent(QPaintEvent *)override{
        if(levels.size()<2)return;
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(track,4,Qt::SolidLine,Qt::RoundCap));
        painter.drawLine(edge,9,width()-edge,9);
        if(value()>=0){
            painter.setPen(QPen(ink,4,Qt::SolidLine,Qt::RoundCap));
            painter.drawLine(edge,9,positionFor(value()),9);
        }
        const auto metrics=fontMetrics();
        painter.setFont(font());
        for(int index=0;index<levels.size();++index){
            const int x=positionFor(index);
            painter.setPen(Qt::NoPen);
            painter.setBrush(index<value()?surface:secondary);
            painter.drawEllipse(QPointF(x,9),2,2);
            const int labelWidth=metrics.horizontalAdvance(levels[index]);
            const int left=qBound(0,x-labelWidth/2,qMax(0,width()-labelWidth));
            painter.setPen(index==value()?ink:secondary);
            painter.drawText(left,31,levels[index]);
        }
        if(value()>=0){
            painter.setPen(QPen(ink,hasFocus()?2:1.5));
            painter.setBrush(surface);
            painter.drawEllipse(QPointF(positionFor(value()),9),6.5,6.5);
        }else if(hasFocus()){
            painter.setPen(QPen(ink,1,Qt::DashLine));
            painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(rect().adjusted(0,0,-1,-1),4,4);
        }
    }
    void mousePressEvent(QMouseEvent *event)override{
        if(event->button()!=Qt::LeftButton){event->ignore();return;}
        setFocus(Qt::MouseFocusReason);
        setSliderDown(true);
        seek(event);
    }
    void mouseMoveEvent(QMouseEvent *event)override{
        if(isSliderDown())seek(event);
    }
    void mouseReleaseEvent(QMouseEvent *event)override{
        if(event->button()==Qt::LeftButton && isSliderDown()){
            seek(event);
            setSliderDown(false);
        }
    }
private:
    static constexpr int edge=17;
    QStringList levels;
    QColor ink,secondary,track,surface;
    int span()const{return qMax(1,width()-2*edge);}
    void seek(QMouseEvent *event){
        setValue(QStyle::sliderValueFromPosition(0,int(levels.size())-1,qRound(event->position().x())-edge,span()));
        event->accept();
    }
};

class ModelPicker : public QFrame {
public:
    enum class Page { Settings, Models, Speeds };
    QWidget *settings,*choices;
    QLabel *effort,*scope,*choiceTitle,*catalogStatus;
    QPushButton *model,*speed,*refresh;
    QToolButton *reset,*back;
    EffortSlider *slider;
    QListWidget *list;
    Page page=Page::Settings;

    explicit ModelPicker(QWidget *parent):QFrame(parent,Qt::Popup|Qt::FramelessWindowHint){
        setObjectName("codexModelPicker");
        setAttribute(Qt::WA_StyledBackground);
        setLayoutDirection(Qt::LeftToRight);
        setAccessibleName("Codex 模型设置");
        auto *layout=new QVBoxLayout(this);
        layout->setContentsMargins(12,10,12,10);
        layout->setSpacing(0);

        settings=new QWidget(this);
        auto *main=new QVBoxLayout(settings);
        main->setContentsMargins(0,0,0,0);
        main->setSpacing(7);
        auto *header=new QHBoxLayout;
        header->setSpacing(6);
        effort=new QLabel(settings);
        effort->setObjectName("codexPickerEffort");
        header->addWidget(effort,1);
        speed=new QPushButton(settings);
        speed->setObjectName("codexPickerSpeed");
        speed->setIconSize(QSize(14,14));
        header->addWidget(speed);
        reset=new QToolButton(settings);
        reset->setObjectName("codexPickerReset");
        reset->setFixedSize(28,28);
        reset->setIconSize(QSize(17,17));
        reset->setToolTip("恢复跟随 Codex");
        reset->setAccessibleName(reset->toolTip());
        header->addWidget(reset);
        main->addLayout(header);

        model=new QPushButton(settings);
        model->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        model->setObjectName("codexPickerModel");
        main->addWidget(model);
        slider=new EffortSlider(settings);
        slider->setObjectName("codexPickerSlider");
        main->addWidget(slider);
        scope=new QLabel(settings);
        scope->setObjectName("codexPickerNote");
        scope->setWordWrap(true);
        main->addWidget(scope);
        layout->addWidget(settings);

        choices=new QWidget(this);
        auto *options=new QVBoxLayout(choices);
        options->setContentsMargins(0,0,0,0);
        options->setSpacing(6);
        auto *top=new QHBoxLayout;
        back=new QToolButton(choices);
        back->setObjectName("codexPickerReset");
        back->setFixedSize(28,28);
        back->setIconSize(QSize(17,17));
        back->setToolTip("返回模型设置");
        back->setAccessibleName(back->toolTip());
        top->addWidget(back);
        choiceTitle=new QLabel(choices);
        top->addWidget(choiceTitle,1);
        refresh=new QPushButton("刷新",choices);
        refresh->setObjectName("codexPickerSpeed");
        refresh->setAccessibleName("刷新模型列表");
        top->addWidget(refresh);
        options->addLayout(top);
        list=new QListWidget(choices);
        list->setObjectName("codexPickerList");
        list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        list->setUniformItemSizes(true);
        list->setTextElideMode(Qt::ElideRight);
        options->addWidget(list);
        catalogStatus=new QLabel(choices);
        catalogStatus->setObjectName("codexPickerNote");
        catalogStatus->setWordWrap(true);
        options->addWidget(catalogStatus);
        layout->addWidget(choices);
        showPage(Page::Settings);
    }
    void showPage(Page value){
        page=value;
        settings->setVisible(page==Page::Settings);
        choices->setVisible(page!=Page::Settings);
        choiceTitle->setText(page==Page::Speeds?"速度":"选择模型");
        list->setAccessibleName(choiceTitle->text());
        refresh->setVisible(page==Page::Models);
    }
    void fitAbove(QWidget *anchor,QWidget *dock){
        const auto area=dock->screen()->availableGeometry();
        setFixedWidth(qMin(qMin(dock->width()-24,352),area.width()-16));
        layout()->activate();
        resize(width(),heightForWidth(width())>0?heightForWidth(width()):sizeHint().height());
        const int left=qMin(anchor->mapToGlobal(QPoint()).x(),
                            dock->mapToGlobal(QPoint(dock->width()-width()-8,0)).x());
        const int above=anchor->mapToGlobal(QPoint(0,-height()-7)).y();
        const int below=anchor->mapToGlobal(QPoint(0,anchor->height()+7)).y();
        const int top=above>=area.top()?above:below;
        move(qBound(area.left(),left,qMax(area.left(),area.right()-width()+1)),
             qBound(area.top(),top,qMax(area.top(),area.bottom()-height()+1)));
    }
};
