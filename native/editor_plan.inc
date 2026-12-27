namespace EditorPlan {

struct Span {
    qsizetype start=-1,end=-1;
    bool valid() const { return start>=0 && end>start; }
};

struct Patch {
    qsizetype start,length;
    QString replacement;
    QString label;
    qsizetype item=0;
};

static QString textValue(const QJsonObject &object,const QString &key){
    return object.value(key).toString().replace("\r\n","\n");
}

static Span argument(const QString &syntax,qsizetype offset){
    while(offset<syntax.size() && syntax[offset].isSpace())++offset;
    if(offset==syntax.size() || syntax[offset]!='{')return {};
    int depth=1;
    for(auto i=offset+1;i<syntax.size();++i){
        if(syntax[i]=='{')++depth;
        else if(syntax[i]=='}' && --depth==0)return {offset,i+1};
    }
    return {};
}

static bool commandLetter(QChar ch){
    return (ch>='a' && ch<='z') || (ch>='A' && ch<='Z') || ch=='@';
}

// Mask comments and literal TeX for structural searches. Record real, standalone
// comment lines separately so an explicit range can use them as delimiters.
static QString latexSyntax(const QString &source,QHash<qsizetype,qsizetype> &commentLines){
    static const QSet<QString> literalEnvironments={
        "verbatim","verbatim*","Verbatim","BVerbatim","LVerbatim","lstlisting","minted","comment"
    };
    static const QRegularExpression literalStart(R"(\s*\{([A-Za-z]+\*?)\})");
    auto syntax=source;
    auto mask=[&](qsizetype first,qsizetype end){
        for(auto i=first;i<end;++i)if(syntax[i]!='\n')syntax[i]=' ';
    };
    for(qsizetype i=0;i<source.size();){
        const auto ch=source[i];
        if(ch=='%'){
            const auto end=source.indexOf('\n',i);
            const auto stop=end<0?source.size():end;
            const auto lineStart=i==0?0:source.lastIndexOf('\n',i-1)+1;
            if(QStringView(source).mid(lineStart,i-lineStart).trimmed().isEmpty())
                commentLines.insert(i,stop);
            mask(i,stop);
            i=end<0?source.size():end+1;
            continue;
        }
        if(ch!='\\' || i+1==source.size()){
            ++i;continue;
        }
        auto end=i+1;
        while(end<source.size() && commandLetter(source[end]))++end;
        if(end==i+1){
            // Keep control symbols out of brace and command matching.
            mask(i,i+2);
            i+=2;continue;
        }
        const auto name=QStringView(source).mid(i+1,end-i-1);
        if(name==u"verb"){
            auto delimiter=end;
            if(delimiter<source.size() && source[delimiter]=='*')++delimiter;
            if(delimiter<source.size() && !source[delimiter].isSpace()){
                auto close=delimiter+1;
                while(close<source.size() && source[close]!='\n' && source[close]!=source[delimiter])++close;
                end=close<source.size() && source[close]!='\n'?close+1:close;
            }
            mask(i,end);
        }else if(name==u"begin"){
            const auto match=literalStart.match(source,end,QRegularExpression::NormalMatch,
                                                QRegularExpression::AnchorAtOffsetMatchOption);
            const auto environment=match.captured(1);
            if(literalEnvironments.contains(environment)){
                const QRegularExpression close(R"(\\end\s*\{)"+QRegularExpression::escape(environment)+R"(\})");
                const auto finish=close.match(source,match.capturedEnd());
                end=finish.hasMatch()?finish.capturedEnd():source.size();
                mask(i,end);
            }
        }
        i=end;
    }
    return syntax;
}

class Snapshot {
    const QString &source;
    QString structure;
    QHash<qsizetype,qsizetype> commentLines;
    Snapshot *document;
    qsizetype documentOffset;
    QString problem;

    const QString &syntax(){
        if(structure.isNull())structure=latexSyntax(source,commentLines);
        return structure;
    }
    bool standaloneComment(qsizetype percent,qsizetype end){
        if(document)return document->standaloneComment(documentOffset+percent,documentOffset+end);
        syntax();
        const auto stop=commentLines.value(percent,-1);
        if(stop<0 || end>stop)return false;
        return QStringView(source).mid(end,stop-end).trimmed().isEmpty();
    }

    Span heading(const QString &title){
        static const QRegularExpression sections(R"(\\((?:sub){0,2}section)(?![A-Za-z@])\*?\s*(?:\[[^\]\n]*\]\s*)?)");
        static const QRegularExpression documentEnd(R"(\\end\s*\{document\})");
        const auto &tex=syntax();
        auto matches=sections.globalMatch(tex);
        Span result;
        qsizetype level=-1;
        while(matches.hasNext()){
            const auto match=matches.next();
            const auto name=argument(tex,match.capturedEnd());
            if(!name.valid())continue;
            const auto commandLevel=match.capturedLength(1);
            if(result.valid() && commandLevel<=level && result.end==tex.size())result.end=match.capturedStart();
            if(!tex.mid(name.start+1,name.end-name.start-2).contains(title))continue;
            if(result.valid())return {};
            result={match.capturedStart(),tex.size()};
            level=commandLevel;
        }
        if(result.valid()){
            const auto close=documentEnd.match(tex,result.start);
            if(close.hasMatch())result.end=qMin(result.end,close.capturedStart());
        }
        return result;
    }

    Span environment(const QString &name,Span anchor){
        const auto &tex=syntax();
        const QRegularExpression boundaries(R"(\\(begin|end)\s*\{\s*)"+QRegularExpression::escape(name)+R"(\s*\})");
        auto matches=boundaries.globalMatch(tex);
        QList<qsizetype> openings;
        while(matches.hasNext()){
            const auto match=matches.next();
            if(match.captured(1)=="begin"){
                openings.append(match.capturedStart());
            }else if(!openings.isEmpty()){
                const auto start=openings.takeLast();
                if(start<=anchor.start && match.capturedEnd()>=anchor.end)
                    return {start,match.capturedEnd()};
            }
        }
        return {};
    }

    Span literal(const QString &anchor,const QString &label,qsizetype from=0,bool allowComment=false){
        const auto trimmed=QStringView(anchor).trimmed();
        const bool marker=allowComment && trimmed.startsWith('%') && !trimmed.contains('\n');
        if(trimmed.isEmpty() || (marker && trimmed.mid(1).trimmed().isEmpty())){
            problem=label+"缺少可辨认的原文。";
            return {};
        }
        const auto &tex=syntax();
        qsizetype match=-1;
        for(auto at=source.indexOf(anchor,from);at>=0;at=source.indexOf(anchor,at+1)){
            if(marker){
                const auto percent=at+anchor.indexOf('%');
                if(!standaloneComment(percent,percent+trimmed.size()))continue;
            }else if(QStringView(tex).mid(at,anchor.size()).trimmed().isEmpty())continue;
            if(match>=0){
                problem=label+"重复，无法唯一定位。请补充能区分位置的上下文。";
                return {};
            }
            match=at;
        }
        if(match<0){
            problem=marker?label+"未匹配到完整的独立注释行。":label+"未在有效源码中找到。";
            return {};
        }
        return {match,match+anchor.size()};
    }

    bool declarationEndsWithin(qsizetype position,qsizetype limit){
        static const QRegularExpression groups(R"(\\(?:begingroup|endgroup)(?![A-Za-z@])|[{}])");
        int depth=0;
        auto tokens=groups.globalMatch(syntax());
        while(tokens.hasNext()){
            const auto token=tokens.next();
            const bool opens=token.captured()=="{" || token.captured()=="\\begingroup";
            if(token.capturedStart()<position){
                depth+=opens?1:-1;
            }else{
                if(depth<=0 || token.capturedEnd()>limit)return false;
                if(!opens && --depth==0)return true;
                if(opens)++depth;
            }
        }
        return false;
    }

public:
    explicit Snapshot(const QString &text,Snapshot *parent=nullptr,qsizetype offset=0):
        source(text),document(parent),documentOffset(offset){}
    QString locationProblem()const{return problem;}

    Span locate(const QJsonObject &target){
        problem.clear();
        if(target.contains("heading")){
            const auto title=textValue(target,"heading").trimmed();
            const auto result=title.isEmpty()?Span{}:heading(title);
            if(!result.valid())problem="指定的章节标题缺失或重复，无法唯一定位。";
            return result;
        }
        if(target.contains("start") || target.contains("end")){
            const auto start=textValue(target,"start"),end=textValue(target,"end");
            const auto first=literal(start,"范围起点",0,true);
            if(!first.valid())return {};
            if(start==end)return first;
            const auto last=literal(end,"起点之后的范围终点",first.end,true);
            return last.valid()?Span{first.start,last.end}:Span{};
        }
        const auto anchor=literal(textValue(target,"anchor"),"定位原文");
        if(!target.contains("environment") || !anchor.valid())return anchor;
        static const QRegularExpression environmentName(R"(\A[A-Za-z][A-Za-z0-9*@_-]*\z)");
        const auto name=target.value("environment").toString();
        const auto range=environmentName.match(name).hasMatch()?environment(name,anchor):Span{};
        if(!range.valid())problem="定位原文不在指定的完整环境中。";
        return range;
    }

    QString removeColor(Span target,const QString &color,QList<Patch> &patches){
        static const QRegularExpression commands(R"(\\(?:text)?color(?![A-Za-z@]))");
        const auto &tex=syntax();
        auto matches=commands.globalMatch(tex,target.start);
        while(matches.hasNext()){
            const auto match=matches.next();
            const auto start=match.capturedStart();
            if(start>=target.end)break;
            const auto name=argument(tex,match.capturedEnd());
            if(!name.valid() || tex.mid(name.start+1,name.end-name.start-2).trimmed()!=color)continue;
            if(name.end>target.end || source.mid(start,name.end-start).contains('%'))
                return "指定范围没有覆盖完整的颜色命令。";
            if(match.captured()=="\\textcolor"){
                const auto content=argument(tex,name.end);
                if(!content.valid() || content.end>target.end)
                    return "指定范围没有覆盖完整的着色内容。";
            }else if(!declarationEndsWithin(start,target.end)){
                return "颜色声明的作用范围可能超出指定位置。请指定整个着色块后重试。";
            }else{
                const auto lineStart=start==0?0:source.lastIndexOf('\n',start-1)+1;
                const auto lineEnd=source.indexOf('\n',name.end);
                if(lineStart>=target.start && lineEnd>=0 && lineEnd<target.end &&
                   source.mid(lineStart,start-lineStart).trimmed().isEmpty() &&
                   source.mid(name.end,lineEnd-name.end).trimmed().isEmpty()){
                    // Removing an entire declaration line avoids introducing a TeX paragraph break.
                    patches.append({lineStart,lineEnd+1-lineStart,{}});
                    continue;
                }
            }
            // Leave TeX groups intact so scoped definitions and other formatting keep their meaning.
            patches.append({start,name.end-start,{}});
        }
        return {};
    }
};

static QString legacyPatch(const QJsonObject &object,const QString &source,Snapshot &snapshot,QList<Patch> &patches){
    const auto before=textValue(object,"before"),after=textValue(object,"after");
    if(before.isEmpty() || !object.value("after").isString() ||
       (object.contains("prefix") && !object.value("prefix").isString()) ||
       (object.contains("suffix") && !object.value("suffix").isString()))
        return "文字替换缺少有效的原文或替换内容。";
    const auto prefix=textValue(object,"prefix"),suffix=textValue(object,"suffix");
    Span bounds{0,source.size()};
    if(object.contains("within")){
        // Resolve against the trusted original before applying any changes.
        // An invalid qualifier must never widen the search to the entire file.
        const auto within=object.value("within").toObject();
        if(within.isEmpty())return "缺少有效的定位范围。";
        bounds=snapshot.locate(within);
        if(!bounds.valid())return "限定范围无法核对。"+snapshot.locationProblem();
    }
    qsizetype start=-1;
    const auto first=source.indexOf(before,bounds.start);
    for(auto at=first;at>=0 && at+before.size()<=bounds.end;at=source.indexOf(before,at+1)){
        if(at<prefix.size() || source.mid(at-prefix.size(),prefix.size())!=prefix ||
           source.mid(at+before.size(),suffix.size())!=suffix)continue;
        if(start>=0)return QString("原文在第 %1 行和第 %2 行等位置重复，请指定章节或补充前后文。")
            .arg(QStringView(source).left(start).count('\n')+1).arg(QStringView(source).left(at).count('\n')+1);
        start=at;
    }
    if(start<0)return first<0 || first+before.size()>bounds.end?"返回的原文在发送时指定的范围中找不到。":"原文存在，但返回的前后定位文字与发送时的文稿不符。";
    if(before!=after)patches.append({start,before.size(),after});
    return {};
}

static Span wholeLines(const QString &source,Span target){
    const auto start=target.start==0?0:source.lastIndexOf('\n',target.start-1)+1;
    const auto last=target.end>0 && source[target.end-1]=='\n'?target.end-1:source.indexOf('\n',target.end);
    const auto end=last<0?source.size():last;
    if(end<target.end-1 || !source.mid(start,target.start-start).trimmed().isEmpty())return {};
    if(end>target.end && !source.mid(target.end,end-target.end).trimmed().isEmpty())return {};
    return {start,end};
}

static QString structuralPatches(const QJsonObject &object,const QString &source,Snapshot &snapshot,QList<Patch> &patches){
    const auto op=object.value("op").toString();
    if(op=="move"){
        const auto destination=snapshot.locate(object.value("destination").toObject());
        if(!destination.valid())return "移入位置的"+snapshot.locationProblem();
        const auto targets=object.value("targets").toArray();
        if(targets.isEmpty() || (object.contains("placeholder") && !object.value("placeholder").isString()))
            return "移动方案缺少原文范围或有效的替换说明。";
        const auto placeholder=textValue(object,"placeholder");
        QList<Span> ranges;
        for(const auto &item:targets){
            const auto span=snapshot.locate(item.toObject());
            if(!span.valid())return "待移动原文的"+snapshot.locationProblem();
            if(span.start<destination.end && destination.start<span.end)
                return "移动的原文与目标位置重叠。";
            ranges.append(span);
        }
        std::sort(ranges.begin(),ranges.end(),[](Span a,Span b){return a.start<b.start;});
        QString inserted;
        for(const auto span:ranges){
            inserted+="\n\n"+source.mid(span.start,span.end-span.start);
            patches.append({span.start,span.end-span.start,placeholder,"移出原文"});
        }
        // Anchor at the end of the destination without replacing its full contents.
        const auto tailStart=qMax(destination.start,destination.end-64);
        const auto tail=source.mid(tailStart,destination.end-tailStart);
        patches.append({tailStart,tail.size(),tail+inserted,"移入位置"});
        return {};
    }
    const auto target=snapshot.locate(object.value("target").toObject());
    if(!target.valid())return snapshot.locationProblem();
    if(op=="remove_color"){
        static const QRegularExpression colorName(R"(\A[A-Za-z][A-Za-z0-9_-]*\z)");
        const auto color=object.value("color").toString();
        if(!colorName.match(color).hasMatch())return "缺少有效的颜色名称。";
        return snapshot.removeColor(target,color,patches);
    }
    if(op=="comment"){
        const auto lines=wholeLines(source,target);
        if(!lines.valid())return "注释范围必须涵盖完整的 TeX 源码行。";
        static const QRegularExpression content(R"((?m)^([^\S\n]*)(?=[^\s%]))");
        const auto original=source.mid(lines.start,lines.end-lines.start);
        auto revised=original;
        revised.replace(content,R"(\1% )");
        if(revised!=original)patches.append({lines.start,lines.end-lines.start,revised});
        return {};
    }
    if(op=="replace_range" && object.value("after").isString()){
        const auto after=textValue(object,"after");
        if(source.mid(target.start,target.end-target.start)!=after)
            patches.append({target.start,target.end-target.start,after});
        return {};
    }
    return "修改方案的操作或参数无效。";
}

// A failed, verified turn can be retried locally after the author restores its
// targets. Re-resolve every operation, including move destinations, and bind
// their exact source and replacement without persisting any manuscript text.
static QString retryTargets(const QJsonObject &plan,const QJsonObject &context){
    if(context.value("scope")!="document" || context.value("editDocument").toBool() ||
       plan.value("action")!="apply")return {};
    const auto source=context.value("text").toString();
    Snapshot snapshot(source);
    QJsonArray targets;
    for(const auto &entry:plan.value("edits").toArray()){
        const auto object=entry.toObject();
        const auto scope=object.value("scope").toString();
        if(!scope.isEmpty() && scope!="document")return {};
        QList<Patch> patches;
        const auto error=object.contains("op")?structuralPatches(object,source,snapshot,patches)
                                              :legacyPatch(object,source,snapshot,patches);
        if(!error.isEmpty() || patches.isEmpty())return {};
        for(const auto &p:patches){
            const auto end=p.start+p.length;
            const auto startLine=p.start?source.lastIndexOf('\n',p.start-1)+1:0;
            const auto endLine=source.indexOf('\n',end);
            const auto left=qMax(startLine,p.start-64);
            const auto right=endLine<0?qMin(source.size(),end+64):qMin(endLine,end+64);
            const auto anchor=source.mid(left,right-left);
            if(anchor.isEmpty() || source.indexOf(anchor)!=left || source.lastIndexOf(anchor)!=left)return {};
            targets.append(QJsonArray{anchor,qint64(p.start-left),qint64(p.length),p.replacement});
        }
    }
    if(targets.isEmpty())return {};
    return QString::fromLatin1(EditOrigin::hash({{"file",context.value("file")},{"targets",targets}}).toHex());
}

} // namespace EditorPlan
