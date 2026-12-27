// The local notices viewer is available from Aa without a network request.
QPointer<QDialog> licenseDialog;
QDialog *infoDialog(const QString &name,const QString &title,int width){
    auto *box=new QDialog(window);
    box->setObjectName(name);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setWindowModality(Qt::WindowModal);
    box->setWindowTitle(title);
    box->setWindowIcon(toggle->icon());
    box->setFont(dock->font());
    box->setMinimumWidth(qMin(width,window->screen()->availableGeometry().width()-48));
    auto *layout=new QVBoxLayout(box);
    layout->setContentsMargins(22,18,22,18);layout->setSpacing(12);
    auto *heading=new QHBoxLayout();
    auto *logo=new QLabel(box);logo->setPixmap(toggle->icon().pixmap(32,32));
    auto *nameLabel=new QLabel(title,box);
    auto font=nameLabel->font();font.setPixelSize(18);font.setBold(true);nameLabel->setFont(font);
    heading->addWidget(logo);heading->addSpacing(4);heading->addWidget(nameLabel,1);
    layout->addLayout(heading);
    return box;
}
QLabel *infoNote(QDialog *box,const QString &text){
    auto *label=new QLabel(text,box);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    box->layout()->addWidget(label);
    return label;
}
void showLicenseDialog(){
    if(licenseDialog && licenseDialog->isVisible()){licenseDialog->raise();return;}
    auto *box=infoDialog("texAssistantLicense","TeX Assistant · 开源许可与源码",570);
    licenseDialog=box;
    infoNote(box,QString("v%1   ·   Copyright (C) 2026 TeX Assistant contributors").arg(sidebarVersion));
    infoNote(box,"自有代码采用 GNU AGPL 第 3 版（仅此版本），不提供担保。可按许可修改和再分发。Qt Core、Gui、Widgets 通过动态链接使用，适用 GNU LGPL 第 3 版。");
    infoNote(box,QString("对应源码与安装包一起提供。\nTeX-Assistant-v%1-source.zip").arg(sidebarVersion));
    auto *choice=new QComboBox(box);
    auto *text=new QPlainTextEdit(box);text->setReadOnly(true);
    text->setMinimumHeight(200);
    box->layout()->addWidget(choice);
    box->layout()->addWidget(text);
    const QDir base(config.value("applicationRoot").toString());
    const QStringList files={"NOTICE","LICENSE","THIRD_PARTY_NOTICES.md","licenses/LGPL-3.0.txt",
        "licenses/GPL-3.0.txt","docs/SAFETY.md","docs/PROVENANCE.md"};
    choice->addItems(files);
    const auto show=[base,files,text](int pos){
        if(pos<0 || pos>=files.size())return;
        QFile f(base.filePath(files[pos]));
        if(!f.open(QIODevice::ReadOnly)){text->setPlainText("请在解压目录中查看 "+files[pos]);return;}
        text->setPlainText(QString::fromUtf8(f.read(512*1024)));
        text->moveCursor(QTextCursor::Start);
    };
    connect(choice,&QComboBox::currentIndexChanged,box,show);
    show(choice->currentIndex());
    auto *close=new QDialogButtonBox(QDialogButtonBox::Close,box);
    connect(close,&QDialogButtonBox::rejected,box,&QDialog::accept);
    box->layout()->addWidget(close);
    connect(box,&QDialog::finished,this,[this]{QTimer::singleShot(0,this,[this]{diagnostic();});});
    box->resize(600,520);box->show();diagnostic();
}
