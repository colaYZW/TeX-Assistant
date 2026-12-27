namespace EditReceipt {

struct Lines {
    const QString &text;
    QList<qsizetype> starts{0};
    explicit Lines(const QString &source):text(source){
        for(qsizetype offset=0;(offset=text.indexOf('\n',offset))>=0;++offset)starts.append(offset+1);
    }
    int line(qsizetype offset)const{
        return int(std::upper_bound(starts.begin(),starts.end(),offset)-starts.begin())-1;
    }
    qsizetype end(int line)const{return starts.value(line+1,text.size());}
    QJsonObject anchor(int line,int lineBase,qsizetype focus=-1)const{
        const auto target=focus<0?starts[line]:focus;
        const auto start=qMax(starts[qMax(0,line-1)],target-300);
        const auto limit=qMin(end(line+1),target+300);
        return {{"line",line+lineBase+1},{"anchor",text.mid(start,limit-start)},{"leading",qint64(target-start)}};
    }
};

struct Hunk {
    int beforeFirst,beforeLast,afterFirst,afterLast;
    qsizetype beforeFocus,beforeEnd,afterFocus,afterEnd;
    bool removed,added;
    QString label;
};

static QJsonArray sampleLines(const Lines &source,int first,int last,bool changed,int lineBase,qsizetype focus,qsizetype focusEnd,
                              QJsonObject &expanded,const QString &part){
    QJsonArray rows;
    const int starting=qMax(0,first-1);
    const int ending=qMin(int(source.starts.size())-1,last+1);
    bool clipped=false;
    for(int line=starting;line<=ending;++line){
        if(line>=first+10 && line<last-3){
            rows.append(QJsonObject{{"omitted",last-3-line}});
            line=last-4;
            clipped=true;
            continue;
        }
        const auto begin=source.starts[line];
        auto text=source.text.mid(begin,source.end(line)-begin);
        if(text.endsWith('\n'))text.chop(1);
        const bool affected=changed && line>=first && line<=last;
        const qsizetype previewLength=affected?150:60;
        qsizetype visibleStart=begin;
        if(text.size()>previewLength){
            const auto offset=qBound<qsizetype>(0,focus-begin-previewLength/2,text.size()-previewLength);
            const bool tail=offset+previewLength<text.size();
            text=text.mid(offset,previewLength);
            if(offset)text.prepend("…");
            if(tail)text.append("…");
            visibleStart+=offset-(offset?1:0);
            clipped=true;
        }
        QJsonObject row{{"line",line+lineBase+1},{"text",text},{"changed",affected}};
        if(affected && line==first && focusEnd>focus && focus>=visibleStart && focus<visibleStart+text.size()){
            row.insert("start",qint64(focus-visibleStart));
            row.insert("length",qint64(qMin(focusEnd,visibleStart+text.size())-focus));
        }
        rows.append(row);
    }
    if(clipped){
        const auto block=source.text.mid(source.starts[starting],source.end(ending)-source.starts[starting]);
        expanded.insert(part,QJsonObject{{"text",QString::fromLatin1(qCompress(block.toUtf8()).toBase64())},
            {"start",starting+lineBase+1},{"first",first+lineBase+1},{"last",last+lineBase+1},{"changed",changed}});
    }
    return rows;
}

static QJsonArray hunks(const QString &before,const QString &after,const QJsonArray &edits,int lineBase=0){
    if(before==after)return {};
    auto ordered=edits;
    if(ordered.isEmpty())ordered.append(QJsonObject{{"start",0},{"end",qint64(before.size())},{"after",after}});
    QList<QJsonObject> patches;
    for(const auto &change:ordered)patches.append(change.toObject());
    std::sort(patches.begin(),patches.end(),[](const auto &a,const auto &b){
        return a.value("start").toInteger()<b.value("start").toInteger();
    });
    const Lines oldLines(before),newLines(after);
    QList<Hunk> groups;
    qsizetype shifted=0;
    for(const auto &patch:patches){
        const auto start=patch.value("start").toInteger(-1),end=patch.value("end").toInteger(-1);
        if(start<0 || end<start || end>before.size())continue;
        const auto old=QStringView(before).mid(start,end-start);
        const auto replacement=patch.value("after").toString();
        const auto newStart=start+shifted;
        shifted+=replacement.size()-old.size();
        if(old==replacement)continue;
        qsizetype prefix=0,suffix=0;
        const auto limit=qMin(old.size(),replacement.size());
        while(prefix<limit && old[prefix]==replacement[prefix])++prefix;
        while(suffix<limit-prefix && old[old.size()-suffix-1]==replacement[replacement.size()-suffix-1])++suffix;
        const auto beforeStart=start+prefix,beforeEnd=end-suffix;
        auto afterStart=newStart+prefix;
        const auto afterEnd=newStart+replacement.size()-suffix;
        const bool startsNewLines=beforeStart==beforeEnd && afterStart<afterEnd && after[afterStart]=='\n' &&
            (beforeStart==before.size() || before[beforeStart]=='\n');
        const bool insertsLines=startsNewLines || (beforeStart==beforeEnd && afterStart<afterEnd &&
            beforeStart==oldLines.starts[oldLines.line(beforeStart)] && after[afterEnd-1]=='\n');
        const bool deletesLines=afterStart==afterEnd && beforeStart<beforeEnd &&
            beforeStart==oldLines.starts[oldLines.line(beforeStart)] && before[beforeEnd-1]=='\n';
        if(startsNewLines)++afterStart;
        Hunk h{oldLines.line(beforeStart),oldLines.line(qMax(beforeStart,end-suffix-1)),
               newLines.line(afterStart),newLines.line(qMax(afterStart,newStart+replacement.size()-suffix-1)),
               beforeStart,beforeEnd,afterStart,afterEnd,
               !insertsLines,!deletesLines,patch.value("label").toString()};
        const bool contiguous=!groups.isEmpty() && groups.last().label==h.label &&
            groups.last().removed==h.removed && groups.last().added==h.added &&
            h.beforeFirst<=groups.last().beforeLast+1 && h.afterFirst<=groups.last().afterLast+1;
        if(contiguous){
            groups.last().beforeLast=qMax(groups.last().beforeLast,h.beforeLast);
            groups.last().afterLast=qMax(groups.last().afterLast,h.afterLast);
        }else groups.append(h);
    }
    QJsonArray result;
    for(const auto &h:groups){
        QJsonObject expanded;
        QJsonObject hunk{
            {"label",h.label},{"before",sampleLines(oldLines,h.beforeFirst,h.beforeLast,h.removed,lineBase,h.beforeFocus,h.beforeEnd,expanded,"before")},
            {"after",sampleLines(newLines,h.afterFirst,h.afterLast,h.added,lineBase,h.afterFocus,h.afterEnd,expanded,"after")},
            {"oldTarget",oldLines.anchor(h.beforeFirst,lineBase,h.beforeFocus)},
            {"newTarget",newLines.anchor(h.afterFirst,lineBase,h.afterFocus)}
        };
        if(!expanded.isEmpty())hunk.insert("expanded",expanded);
        result.append(hunk);
    }
    return result;
}

static QJsonArray expandedLines(const QJsonObject &details){
    const auto raw=qUncompress(QByteArray::fromBase64(details.value("text").toString().toLatin1()));
    const auto text=QString::fromUtf8(raw);
    auto lines=text.split('\n');
    if(text.endsWith('\n'))lines.removeLast();
    auto line=details.value("start").toInt();
    const auto first=details.value("first").toInt(),last=details.value("last").toInt();
    QJsonArray result;
    for(const auto &row:lines){
        result.append(QJsonObject{{"line",line},{"text",row},
            {"changed",details.value("changed").toBool() && line>=first && line<=last}});
        ++line;
    }
    return result;
}

// A model often returns an entire paragraph to change a few words. Keep the
// inverse limited to the differing text, with exact local context to either
// side. A subsequent change to another sentence must survive a targeted undo.
static bool fieldEdge(const QString &source,qsizetype at,qsizetype distance){
    const auto ch=source[at];
    if((ch=='.' || ch==',') && at && at+1<source.size() && source[at-1].isDigit() && source[at+1].isDigit())return false;
    return (ch.isSpace() && distance>=3) || QStringView(u"\n。！？；，、：.!?;,:").contains(ch);
}

static QString undoData(const QString &before,const QString &after,const QJsonArray &edits,bool anchorsOnly=false){
    QJsonArray undo;
    auto shift=after.size()-before.size();
    for(const auto &item:edits){
        const auto patch=item.toObject();
        const auto start=patch.value("start").toInteger(),end=patch.value("end").toInteger();
        const auto text=patch.value("after").toString();
        const auto original=before.mid(start,end-start);
        shift-=text.size()-original.size();
        if(original==text)continue;
        qsizetype prefix=0,suffix=0;
        const auto common=qMin(original.size(),text.size());
        while(prefix<common && original[prefix]==text[prefix])++prefix;
        if(prefix && text[prefix-1].isHighSurrogate())--prefix;
        while(suffix<common-prefix && original[original.size()-suffix-1]==text[text.size()-suffix-1])++suffix;
        if(suffix && text[text.size()-suffix].isLowSurrogate())--suffix;
        const qsizetype pos=start+shift+prefix,limit=start+shift+text.size()-suffix;
        // Match adjacent text on the same lines so that a new note in a
        // different paragraph doesn't prevent undo. A deletion needs both edges.
        auto left=qMax<qsizetype>(0,pos-96),right=qMin<qsizetype>(after.size(),limit+96);
        if(pos!=limit){
            if(pos)left=qMax(left,after.lastIndexOf('\n',pos-1));
            const auto newline=after.indexOf('\n',limit);
            if(newline>=0)right=qMin(right,newline+1);
        }
        auto anchor=after.mid(left,right-left);
        if(anchor.isEmpty() || after.indexOf(anchor)!=after.lastIndexOf(anchor)){
            left=qMax<qsizetype>(0,pos-128);
            right=qMin<qsizetype>(after.size(),limit+128);
            anchor=after.mid(left,right-left);
        }
        const bool unique=!anchor.isEmpty() && after.indexOf(anchor)==left && after.lastIndexOf(anchor)==left;
        QJsonObject inverse{{"offset",qint64(pos)},{"leading",qint64(pos-left)},{"length",qint64(limit-pos)},
                            {"anchor",anchor},{"unique",unique}};
        if(!anchorsOnly)inverse.insert("original",original.mid(prefix,original.size()-prefix-suffix));
        if(unique){
            // A line may be pasted elsewhere after the original was reverted.
            // If a unique neighbour survives, don't follow the copy across it.
            const auto remember=[&](const char *name,QString value){
                value=value.trimmed();
                if(value.size()>=4 && after.indexOf(value)==after.lastIndexOf(value) && after.contains(value))
                    inverse.insert(name,value);
            };
            const auto prev=after.mid(qMax<qsizetype>(0,left-128),qMin<qsizetype>(128,left)).trimmed();
            const auto next=after.mid(right,128).trimmed();
            remember("neighbourBefore",prev.section('\n',-1).right(80));
            remember("neighbourAfter",next.section('\n',0,0).left(80));
            // Keep the full anchor as the primary check. The alternative is
            // valid only if it independently identifies the exact same site.
            auto first=pos,last=limit;
            while(first>left && pos-first<24){
                --first;
                if(fieldEdge(after,first,pos-first))break;
            }
            while(last<right && last-limit<24){
                ++last;
                if(fieldEdge(after,last-1,last-limit))break;
            }
            // With no delimiter at a file boundary, an extension can change
            // the very same word or number ("20" becomes "200").
            if(first==0 && after.front().isLetterOrNumber())inverse.insert("wordAtStart",qint64(pos));
            if(last==after.size() && after.back().isLetterOrNumber())inverse.insert("wordAtEnd",qint64(last-limit));
            if(first>left && after[first].isLowSurrogate())--first;
            if(last<right && last && after[last-1].isHighSurrogate())++last;
            const auto local=after.mid(first,last-first);
            if((first>left || last<right) && !local.isEmpty() &&
               after.indexOf(local)==first && after.lastIndexOf(local)==first){
                inverse.insert("localStart",qint64(first-left));
                inverse.insert("localSize",qint64(last-first));
            }
        }
        undo.append(inverse);
    }
    if(undo.isEmpty())return {};
    const auto bytes=QJsonDocument(undo).toJson(QJsonDocument::Compact);
    return QString::fromLatin1(qCompress(bytes).toBase64());
}

// Identify an editor-native undo even after independent changes elsewhere.
// Retain only local verifiers for the pre-edit side, never a second document.
static QString beforeAnchors(const QString &before,const QString &after,const QJsonArray &edits){
    QJsonArray reversed;
    auto shift=after.size()-before.size();
    qsizetype size=0;
    for(const auto &item:edits){
        const auto patch=item.toObject();
        const auto start=patch.value("start").toInteger(),end=patch.value("end").toInteger();
        const auto length=patch.value("after").toString().size();
        size+=end-start;
        if(size>65536 || edits.size()>256)return {};
        shift-=length-(end-start);
        reversed.append(QJsonObject{{"start",qint64(start+shift)},{"end",qint64(start+shift+length)},
                                    {"after",before.mid(start,end-start)}});
    }
    return undoData(after,before,reversed,true);
}

static QJsonObject undoRequest(const QJsonObject &receipt,const QString &body,bool unchanged,bool verifyOnly=false){
    const auto data=QByteArray::fromBase64(receipt.value("undo").toString().toLatin1());
    const auto patches=QJsonDocument::fromJson(qUncompress(data)).array();
    if(patches.isEmpty())return {};
    QString result=body;
    qsizetype first=body.size(),last=-1;
    for(const auto &item:patches){
        const auto patch=item.toObject();
        const auto anchor=patch.value("anchor").toString();
        const auto leading=patch.value("leading").toInteger(-1),length=patch.value("length").toInteger(-1);
        if(leading<0 || length<0 || leading>anchor.size() || length>anchor.size()-leading)return {};
        auto pos=unchanged?patch.value("offset").toInteger(-1)-leading:body.indexOf(anchor);
        if(!unchanged){
            if(!patch.value("unique").toBool())return {};
            if(pos<0 && patch.contains("localStart")){
                const auto left=patch.value("localStart").toInteger(-1),size=patch.value("localSize").toInteger(-1);
                if(left<0 || left>leading || size<=0 || size>anchor.size()-left || left+size<leading+length)return {};
                const auto local=anchor.mid(left,size);
                const auto found=body.indexOf(local);
                if(found<0 || body.lastIndexOf(local)!=found)return {};
                // A decimal or a thousands separator may have been inserted
                // after the previous field delimiter, e.g. 20. -> 20.5.
                const auto stop=found+size-1;
                if((fieldEdge(anchor,left,3) && !fieldEdge(body,found,3)) ||
                   (fieldEdge(anchor,left+size-1,3) && !fieldEdge(body,stop,3)))return {};
                pos=found-left;
            }else if(pos<0 || body.lastIndexOf(anchor)!=pos)return {};
        }else if(pos<0 || pos>body.size() || QStringView(body).mid(pos,anchor.size())!=anchor)return {};
        const auto start=pos+leading,end=start+length;
        if(start<0 || end>first)return {};
        if(!unchanged){
            const auto crossed=[&](const QString &key,bool preceding){
                const auto mark=patch.value(key).toString();
                if(mark.isEmpty())return false;
                const auto location=body.indexOf(mark);
                return location>=0 && location==body.lastIndexOf(mark) &&
                       (preceding?location>=end:location+mark.size()<=start);
            };
            if(crossed("neighbourBefore",true) || crossed("neighbourAfter",false))return {};
        }
        if(!unchanged && patch.contains("wordAtStart")){
            const auto at=start-patch.value("wordAtStart").toInteger();
            if(at<0 || at>start || (at && body.at(at-1).isLetterOrNumber()))return {};
        }
        if(!unchanged && patch.contains("wordAtEnd")){
            const auto at=end+patch.value("wordAtEnd").toInteger();
            if(at<end || at>body.size() || (at<body.size() && body.at(at).isLetterOrNumber()))return {};
        }
        first=start;
        if(last<0)last=end;
        if(!verifyOnly)result.replace(start,length,patch.value("original").toString());
    }
    if(verifyOnly)return {{"verified",true}};
    if(body==result)return {};
    const QJsonObject context{{"file",receipt.value("file")},{"scope","document"},{"text",body}};
    // The editor's range replacement requires a nonempty selection. For the
    // inverse of a deletion, include one unchanged character in that operation.
    if(first==last){
        if(body.isEmpty())return {{"context",context},{"replacement",result}};
        if(last<body.size())last+=body[last].isHighSurrogate()?2:1;
        else first-=body[first-1].isLowSurrogate()?2:1;
    }
    return {{"context",context},
            {"editRange",QJsonArray{qint64(first),qint64(last)}},
            {"replacement",result.mid(first,result.size()-first-(body.size()-last))}};
}

static QString render(const QJsonArray &hunks,bool applied,bool dark,const QSet<int> &expanded){
    const QString ink=dark?"#e6ebf3":"#1f2937", link=dark?"#a7c7ff":"#2456a6";
    const QString surface=dark?"#2b3038":"#f3f5f8", muted=dark?"#b1bed0":"#526172";
    const QString add=dark?"#263e36":"#eaf4f1", old=dark?"#3b352f":"#f4f1ed";
    QString html="<body style='color:"+ink+"'>";
    qsizetype index=0;
    for(const auto &entry:hunks){
        const auto hunk=entry.toObject();
        const auto location=hunk.value(applied?"newTarget":"oldTarget").toObject();
        const auto label=hunk.value("label").toString();
        const auto full=hunk.value("expanded").toObject();
        const bool showingAll=expanded.contains(index);
        html+=QString("<p style='background-color:%1; margin-top:14px; margin-bottom:6px'>"
                      "<a name='change-%4'></a><b>%2</b>&nbsp;&nbsp;<a style='color:%3' href='codex-locate:%4'>第 %5 行</a></p>")
            .arg(surface,label.isEmpty()?QString("修改处 %1").arg(index+1):label.toHtmlEscaped(),link)
            .arg(index).arg(location.value("line").toInt());
        if(!full.isEmpty())html+=QString("<a style='color:%1' href='codex-expand:%2'>%3</a>")
            .arg(link).arg(index).arg(showingAll?"收起完整源码":"展开完整源码");
        for(const auto &part:{"before","after"}){
            const bool newCode=QLatin1StringView(part)=="after";
            html+=QString("<p style='color:%1; margin:3px 0'>%2</p><pre style='margin-top:0; white-space:pre-wrap; font-family:Consolas,monospace'>")
                .arg(muted,newCode?"修改后":"修改前");
            const auto rows=showingAll && full.contains(part)?expandedLines(full.value(part).toObject()):hunk.value(part).toArray();
            for(const auto &row:rows){
                const auto line=row.toObject();
                if(line.contains("omitted")){
                    html+=QString("<span style='color:%1'>… 省略 %2 行</span>\n").arg(muted).arg(line.value("omitted").toInt());
                    continue;
                }
                const bool changed=line.value("changed").toBool();
                const auto sign=changed?(newCode?QString("+"):QString("−")):QString(" ");
                const auto text=line.value("text").toString();
                const auto start=line.value("start").toInt(),length=line.value("length").toInt();
                const auto code=length>0?text.left(start).toHtmlEscaped()+"<b>"+text.mid(start,length).toHtmlEscaped()+
                                              "</b>"+text.mid(start+length).toHtmlEscaped():text.toHtmlEscaped();
                html+=QString("<span style='background-color:%1'>%2 %3  %4</span>\n")
                    .arg(changed?(newCode?add:old):QString("transparent"),sign,
                         QString::number(line.value("line").toInt()),code);
            }
            html+="</pre>";
        }
        ++index;
    }
    if(hunks.isEmpty())html+="<p>没有可显示的差异。</p>";
    return html+"</body>";
}

} // namespace EditReceipt
