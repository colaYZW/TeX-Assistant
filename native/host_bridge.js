// Internal editor bridge. Source text stays data; this script never evaluates it.
(function () {
    var action = app.getManagedAction("codexSidebarBridge/context");
    if (!action || !action.statusTip) return;
    var request;
    try { request = JSON.parse(action.statusTip); } catch (ignored) { return; }
    // TeXstudio 4.9.8 keeps script engines alive. A named registration releases the previous one.
    registerAsBackgroundScript("codex-sidebar-host-bridge");
    function lf(value) { return String(value || "").replace(/\r\n/g, "\n"); }
    function offset(text, line, column) {
        var lines = text.split("\n"), result = 0;
        if (line < 0 || line >= lines.length || column < 0 || column > lines[line].length) return -1;
        for (var i=0; i<line; i++) result += lines[i].length+1;
        return result+column;
    }
    function point(text, position) {
        var before=text.slice(0,position).split("\n");
        return [before.length-1,before[before.length-1].length];
    }
    function reply(value) {
        value.requestId=request.requestId;
        action.toolTip=JSON.stringify(value);
    }
    function bindBuild() {
        if (typeof buildManager==="undefined" || typeof documentManager==="undefined") return false;
        action.buildManager=buildManager;
        action.documents=documentManager;
        return true;
    }
    function buildContext(body) {
        if (!bindBuild()) return {};
        // On TeXstudio 4.9.8 the recursive lookup can terminate the editor
        // after switching between two child documents declaring the same root.
        var source=typeof body==="string"?body:(typeof editor!=="undefined" && editor?lf(editor.text()):"");
        if(!source.trim())return {};
        var directive=/^[\t ]*%[\t ]*![\t ]*tex[\t ]+root[\t ]*=[\t ]*([^\r\n]+)/im.exec(source.slice(0,8192));
        if(typeof action.explicitRoot==="function"){
            var main=action.explicitRoot(app.getCurrentFileName(),directive?directive[1]:"");
            if(directive)return {root:main||"",logHint:""};
        }
        return {
            root:documentManager.getCompileFileName(),
            logHint:documentManager.getLogFileName()
        };
    }
    function selectionRange() {
        return [cursor.startLineNumber(),cursor.startColumnNumber(),cursor.endLineNumber(),cursor.endColumnNumber()];
    }
    function sourceState(file) {
        var state={file:file,title:app.windowTitle,scope:"document"};
        if (cursor.hasSelection()) {
            var range=selectionRange();
            if (range[0]!==range[2] || range[1]!==range[3]) {
                state.scope="selection";
                state.range=range;
            }
        }
        return state;
    }
    function cursorChanges(text,edits,from,to) {
        var changes=[];
        // The applied edits are in reverse document order. Only refine replacements that touch
        // a cursor endpoint. An edit strictly inside the selection already requires collapsing it.
        for (var i=edits.length-1;i>=0;i--) {
            var edit=edits[i], before=text.slice(edit.start,edit.end);
            if (before===edit.after) continue;
            var spans=[];
            if ((edit.start<=from && from<=edit.end) || (edit.start<=to && to<=edit.end)) {
                spans=unchangedSpans(before,edit.after) || unchangedSpans(before,edit.after,true);
            }
            var oldEnd=0,newEnd=0;
            for (var j=0;j<=spans.length;j++) {
                var next=j<spans.length ? spans[j] : [before.length,before.length,edit.after.length];
                if (next[0]!==oldEnd || next[2]!==newEnd)
                    changes.push({start:edit.start+oldEnd,end:edit.start+next[0],length:next[2]-newEnd});
                oldEnd=next[1];
                newEnd=next[2]+next[1]-next[0];
            }
        }
        return changes;
    }
    function mappedPosition(position,changes,afterInsertion) {
        var shift=0;
        for (var i=0;i<changes.length;i++) {
            var change=changes[i];
            if (position<change.start ||
                (position===change.start && change.start===change.end && !afterInsertion)) break;
            if (position<change.end)
                return change.start+shift+Math.min(position-change.start,change.length);
            shift+=change.length-(change.end-change.start);
        }
        return position+shift;
    }
    function restoreCursor(target,text,position,anchor,changes) {
        var from=Math.min(position,anchor),to=Math.max(position,anchor);
        var kept=from<to && !changes.some(function(change){return from<change.end && change.start<to;});
        if (kept) {
            var first=point(text,mappedPosition(from,changes,true));
            var last=point(text,mappedPosition(to,changes,false));
            var origin=anchor===from ? first : last, active=anchor===from ? last : first;
            target.select(origin[0],origin[1],active[0],active[1]);
        } else {
            var location=point(text,mappedPosition(position,changes,true));
            target.moveTo(location[0],location[1]);
        }
        // Assign the final cursor so TeXstudio updates the editor's selection and position signals.
        cursor=target;
    }
    // Bounded exact diff. Only unchanged source spans may receive a generated edit.
    // Work and trace limits avoid quadratic memory growth on unrelated whole-document rewrites.
    function unchangedSpans(oldText,newText,edgesOnly) {
        var prefix=0,suffix=0,n=oldText.length,m=newText.length;
        while(prefix<n && prefix<m && oldText[prefix]===newText[prefix]) prefix++;
        while(suffix<n-prefix && suffix<m-prefix && oldText[n-suffix-1]===newText[m-suffix-1]) suffix++;
        var a=oldText.slice(prefix,n-suffix),b=newText.slice(prefix,m-suffix);
        var spans=[],trace=[],v={1:0},work=0,done=-1;
        if(prefix) spans.push([0,prefix,0]);
        if(a.length && b.length && !edgesOnly) {
            if(Math.abs(a.length-b.length)>1024)return null;
            for(var d=0;d<=1024 && done<0;d++) {
                var saved={};for(var key in v)saved[key]=v[key];trace.push(saved);
                for(var k=-d;k<=d;k+=2) {
                    if(++work>2000000) return null;
                    var left=v[k-1],right=v[k+1];
                    var x=(k===-d || (k!==d && left<right))?right:left+1;
                    var y=x-k;
                    while(x<a.length && y<b.length && a[x]===b[y]) {
                        x++;y++;if(++work>2000000)return null;
                    }
                    v[k]=x;
                    if(x>=a.length && y>=b.length){done=d;break;}
                }
            }
            if(done<0)return null;
            var x=a.length,y=b.length,reverse=[];
            for(var d=done;d>=0;d--) {
                var previous=trace[d],k=x-y;
                var pk=(k===-d || (k!==d && previous[k-1]<previous[k+1]))?k+1:k-1;
                var px=previous[pk],py=px-pk,finish=x;
                while(x>px && y>py){x--;y--;}
                if(finish>x)reverse.push([prefix+x,prefix+finish,prefix+y]);
                x=px;y=py;
            }
            reverse.reverse();spans=spans.concat(reverse);
        }
        if(suffix)spans.push([n-suffix,n,m-suffix]);
        // Join adjacent matching spans, but never across an insertion or deletion.
        var merged=[];
        for(var i=0;i<spans.length;i++){
            var s=spans[i],last=merged[merged.length-1];
            if(last && last[1]===s[0] && last[2]+last[1]-last[0]===s[2])last[1]=s[1];
            else merged.push(s);
        }
        return merged;
    }
    // A diff can align the first digit of a changed number, or a single
    // character of a revised name. Do not splice two revisions of one field.
    function fieldEdge(text,at,direction) {
        var i=direction<0?at-1:at,inner=direction<0?at:at-1;
        var word=/[A-Za-z0-9_@]/,han=/[\u3400-\u9fff]/;
        function decimal(j){
            return text[j]==="." && /\d/.test(text[j-1]) && /\d/.test(text[j+1]);
        }
        if(word.test(text.charAt(inner)) || decimal(inner)){
            while(word.test(text.charAt(i)) || decimal(i))i+=direction;
            if(direction<0 && text.charAt(i)==="\\")i--;
        }else if(han.test(text.charAt(inner))){
            while(han.test(text.charAt(i)) && Math.abs(i-inner)<=4)i+=direction;
        }
        return direction<0?text.slice(i+1,at):text.slice(at,i);
    }
    function sameField(base,live,first,last,at) {
        return fieldEdge(base,first,-1)===fieldEdge(live,at,-1) &&
               fieldEdge(base,last,1)===fieldEdge(live,at+last-first,1);
    }
    // An intact line that moved past a surviving neighbour may belong to
    // another section. Check order, even if the target itself is still unique.
    function sameOrder(base,live,first,last,at) {
        var before=base.slice(Math.max(0,first-192),first).trim().split("\n").pop().trim();
        var after=base.slice(last,last+192).trim().split("\n")[0].trim();
        function crossed(anchor,preceding){
            if(anchor.length<3 || base.indexOf(anchor)!==base.lastIndexOf(anchor))return false;
            var found=live.indexOf(anchor);
            return found>=0 && found===live.lastIndexOf(anchor) &&
                (preceding?found>=at+last-first:found+anchor.length<=at);
        }
        return !crossed(before,true) && !crossed(after,false);
    }
    // Map a verified source interval into the live buffer. A repeated string
    // needs the same unique neighbourhood on both sides of the comparison.
    // Never search for a different occurrence after a known overlap.
    function liveOffset(base,live,spans,first,last) {
        if(base===live)return first;
        var insertion=first===last,needle=base.slice(first,last);
        var unique=!insertion && base.indexOf(needle)===base.lastIndexOf(needle);
        if(unique && live.indexOf(needle)!==live.lastIndexOf(needle))return -1;
        if(spans){
            for(var i=0;i<spans.length;i++){
                var s=spans[i];
                if(first<s[0] || last>s[1])continue;
                var at=s[2]+first-s[0];
                if(insertion && ((first===s[0] && (first!==0 || at!==0)) ||
                    (last===s[1] && (last!==base.length || at!==live.length))))continue;
                var left=Math.max(s[0],first-128),right=Math.min(s[1],last+128);
                var anchor=base.slice(left,right),offset=at-(first-left);
                if(!unique && ((first && left===first) || (last<base.length && right===last)))continue;
                if(!unique && !insertion){
                    // If one of two neighbouring copies disappeared, Myers
                    // can leave a prefix/suffix that identifies the wrong one.
                    var prefix=base.slice(left,last),suffix=base.slice(first,right);
                    if((left===s[0] && left>0 && base.indexOf(prefix)!==base.lastIndexOf(prefix)) ||
                       (right===s[1] && right<base.length && base.indexOf(suffix)!==base.lastIndexOf(suffix)))continue;
                }
                if(anchor && base.indexOf(anchor)===left && base.lastIndexOf(anchor)===left &&
                   live.indexOf(anchor)===offset && live.lastIndexOf(anchor)===offset)return at;
            }
            return -1;
        }
        // The global diff exceeded its budget. Require exact, distinctive
        // evidence at the target instead of rejecting a large unrelated edit.
        if(unique && needle.length>=12){
            var hit=live.indexOf(needle);
            return hit===live.lastIndexOf(needle)?hit:-1;
        }
        for(var width=128;width>=8;width/=2){
            var left=Math.max(0,first-width),right=Math.min(base.length,last+width);
            var anchor=base.slice(left,right);
            if(anchor.length<12 || base.indexOf(anchor)!==left || base.lastIndexOf(anchor)!==left)continue;
            var hit=live.indexOf(anchor);
            if(hit<0 || hit!==live.lastIndexOf(anchor))continue;
            if(insertion && ((first===0 && hit!==0) || (last===base.length && hit+anchor.length!==live.length)))continue;
            return hit+first-left;
        }
        return -1;
    }
    // A returned paragraph can include unchanged sentences for context.
    // Split only at substantial unchanged runs, never on half a UTF-16 pair.
    function changedParts(before,after) {
        var spans=unchangedSpans(before,after) || unchangedSpans(before,after,true);
        var oldPos=0,newPos=0,parts=[];
        for(var i=0;i<=spans.length;i++){
            var s=i<spans.length?spans[i]:[before.length,before.length,after.length];
            var a=s[0],b=s[1],c=s[2];
            if(a<b && a>0 && /[\uDC00-\uDFFF]/.test(before[a])){a++;c++;}
            if(a<b && b<before.length && /[\uD800-\uDBFF]/.test(before[b-1]))b--;
            if(i<spans.length && (b<=a || (b-a<6 && (a || c) &&
                (b!==before.length || c+b-a!==after.length))))continue;
            if(oldPos!==a || newPos!==c)parts.push({start:oldPos,end:a,after:after.slice(newPos,c)});
            oldPos=b;newPos=c+b-a;
        }
        return parts;
    }
    try {
        if (request.op === "bindBuild") { reply({ok:bindBuild()});return; }
        if (request.op === "ping") { reply({ok:true,file:app.getCurrentFileName()});return; }
        if (request.op === "buildContext") { reply({ok:true,build:buildContext()});return; }
        if (request.op === "projectCheck") {
            // Only the local bridge sees unsaved source. The reply must not
            // contain any manuscript content or unrelated filenames.
            var folder=String(request.folder||"").replace(/\\/g,"/").toLowerCase()+"/";
            var removed=request.removed,docs=documentManager.documents;
            if(folder.length<=3 || !Array.isArray(removed) || !docs || typeof docs.length!=="number"){
                reply({ok:false,error:"无法检查打开的文稿，已保留项目文件。"});return;
            }
            var needles=removed.map(function(name){
                var base=String(name).split("/").pop().toLowerCase();
                var stem=base.replace(/\.[^.]+$/,"").replace(/[.*+?^$()|[\]{}\\]/g,"\\$&");
                return {base:base,pattern:new RegExp("[/{,]\\s*"+stem+"\\s*[,}]")};
            });
            for(var index=0;index<docs.length;index++){
                var doc=docs[index];
                if(!doc)continue;
                var path=String(doc.fileName||"").replace(/\\/g,"/").toLowerCase();
                if(path.indexOf(folder)!==0 || /(^|\/)\.\.(\/|$)/.test(path))continue;
                var source=String(doc.text()).replace(/\\/g,"/").toLowerCase();
                for(var k=0;k<needles.length;k++){
                    if(source.indexOf(needles[k].base)>=0 || needles[k].pattern.test(source)){
                        reply({ok:false,error:"打开的文稿仍引用该项目文件，已保留。请核对引用后再试。"});return;
                    }
                }
            }
            reply({ok:true,checked:true});return;
        }
        if (typeof editor === "undefined" || !editor) {
            if (request.op === "capture" || request.op === "sourceState" || request.op === "previewSelection" || request.op === "previewDocument") {
                reply({ok:true,context:{}});return;
            }
            reply({ok:false,error:"请先打开目标文稿。"});return;
        }
        var file=app.getCurrentFileName();
        if (request.op === "sourceState" || request.op === "previewSelection") {
            var contextState=sourceState(file);
            if (contextState.scope==="selection" && request.op==="previewSelection") {
                var preview=lf(cursor.selectedText());
                contextState.length=preview.length;
                var limit=Math.min(preview.length,40000);
                var lastUnit=preview.charCodeAt(limit-1);
                if (limit<preview.length && lastUnit>=0xd800 && lastUnit<=0xdbff) limit--;
                contextState.text=preview.slice(0,limit);
            }
            reply({ok:true,context:contextState});return;
        }
        var body=lf(editor.text());
        if (request.op === "previewDocument") {
            var previewLimit=Math.min(body.length,40000);
            var unit=body.charCodeAt(previewLimit-1);
            if(previewLimit<body.length && unit>=0xd800 && unit<=0xdbff)previewLimit--;
            reply({ok:true,context:{file:file,text:body.slice(0,previewLimit),length:body.length}});return;
        }
        if (request.op === "locateEdit") {
            if(!file || request.file!==file){
                reply({ok:false,error:"请先切回这处修改对应的文稿。"});return;
            }
            var anchor=request.anchor,leading=request.leading,line=request.line-1;
            if(typeof anchor!=="string" || !anchor || !Number.isInteger(leading) || leading<0 ||
               !Number.isInteger(line) || line<0){
                reply({ok:false,error:"这处修改没有可核对的源码位置。"});return;
            }
            var first=body.indexOf(anchor);
            if(first<0 || body.lastIndexOf(anchor)!==first || leading>anchor.length){
                reply({ok:false,error:"文稿已变化，这处修改无法唯一定位。"});return;
            }
            var location=point(body,first+leading);
            cursor.moveTo(location[0],location[1]);
            editor.scrollToFirstLine(Math.max(0,location[0]-2));
            try { editor.setFocus(); } catch (ignored) {}
            reply({ok:true,line:cursor.lineNumber()+1});return;
        }
        if (request.op === "capture") {
            var selected=lf(cursor.selectedText());
            if (!selected && body.length>500000) {
                reply({ok:false,error:"当前文稿较长，请先选中需要讨论的部分。"});return;
            }
            var range=selectionRange();
            var start=offset(body,range[0],range[1]),end=offset(body,range[2],range[3]);
            var context={file:file,title:app.windowTitle,scope:selected ? "selection" : "document",text:selected || body,
                         range:range,before:body.slice(Math.max(0,start-64),start),after:body.slice(end,end+64)};
            if (body.length<=2000000) context.document=body;
            if(request.includeProject)context.projectMain=buildContext(body).root || file;
            reply({ok:true,context:context});return;
        }
        if (request.op !== "apply" && request.op !== "validateEdit") {reply({ok:false,error:"未知编辑请求。"});return;}
        var snapshot=request.context || {};
        if (snapshot.file !== file || (!file && snapshot.title !== app.windowTitle)) {
            reply({ok:false,error:"请先切回生成这条建议时的文稿，再应用修改。"});return;
        }
        var original=lf(snapshot.text), start=0, end=body.length;
        var patchSet=Array.isArray(request.edits),direct=patchSet || Array.isArray(request.editRange);
        function matchesSurrounding(position) {
            return body.slice(Math.max(0,position-snapshot.before.length),position)===snapshot.before &&
                   body.slice(position+original.length,position+original.length+snapshot.after.length)===snapshot.after;
        }
        if (snapshot.scope === "selection" && patchSet) {
            // The original selection is verified against its own snapshot below.
            // Only the actual changes have to survive in the current editor.
            if(!original || typeof snapshot.document!=="string"){
                reply({ok:false,error:"缺少完整原文，不能合并等待期间的编辑。"});return;
            }
        } else if (snapshot.scope === "selection") {
            if (!original) {reply({ok:false,error:"原选区为空，未应用修改。"});return;}
            var found=[];
            if (snapshot.document === body && snapshot.range) {
                var r=snapshot.range;
                var initial=offset(body,r[0],r[1]),last=offset(body,r[2],r[3]);
                if (initial>=0 && body.slice(initial,last)===original) found.push(initial);
            } else if (direct) {
                // A direct edit never relocates a selection after the source has changed.
                var range=snapshot.range;
                if (typeof snapshot.document !== "string" && range) {
                    var at=offset(body,range[0],range[1]),until=offset(body,range[2],range[3]);
                    if (at>=0 && body.slice(at,until)===original && matchesSurrounding(at)) found.push(at);
                }
            } else {
                var position=body.indexOf(original);
                while(position>=0 && found.length<2) {
                    if (matchesSurrounding(position)) found.push(position);
                    position=body.indexOf(original,position+Math.max(1,original.length));
                }
            }
            if (found.length!==1) {
                reply({ok:false,error:"原选区已变化或无法唯一定位，未应用修改；请基于最新内容重新提问。"});return;
            }
            start=found[0];end=start+original.length;
        } else if (snapshot.scope !== "document" || (!patchSet && body !== original)) {
            reply({ok:false,error:"文稿已变化，未覆盖现有内容；请基于最新文稿重新生成建议。"});return;
        }
        if (patchSet) {
            // A full snapshot is needed to rebase selection-relative patches safely.
            var base=original,baseOffset=start;
            if(snapshot.scope==="selection"){
                base=lf(snapshot.document);
                var r=snapshot.range;
                baseOffset=r && r.length===4?offset(base,r[0],r[1]):-1;
                if(baseOffset<0 || offset(base,r[2],r[3])!==baseOffset+original.length ||
                   base.slice(baseOffset,baseOffset+original.length)!==original){
                    reply({ok:false,error:"缺少完整原文，不能合并等待期间的编辑。"});return;
                }
            }
            var spans=unchangedSpans(base,body),mapped=[];
            for(var i=0;i<request.edits.length;i++){
                var e=request.edits[i],first=e.start,limit=e.end;
                if(!Number.isInteger(first)||!Number.isInteger(limit)||first<0||first>=limit||limit>original.length||typeof e.after!=="string"){
                    reply({ok:false,error:"修改范围无效，未应用任何改动。"});return;
                }
                first+=snapshot.scope==="selection"?baseOffset:0;
                limit+=snapshot.scope==="selection"?baseOffset:0;
                var needle=base.slice(first,limit),after=lf(e.after);
                if(needle===after)continue;
                var at=liveOffset(base,body,spans,first,limit);
                // An insertion is often encoded as "anchor -> anchor + text".
                // The anchor can survive even when the author already filled
                // that exact gap. Do not insert a second copy beside it.
                var gap=-1;
                if(at>=0 && base!==body && after.length>needle.length){
                    if(after.indexOf(needle)===0)gap=limit;
                    else if(after.slice(-needle.length)===needle)gap=first;
                }
                var occupied=gap>=0 && liveOffset(base,body,spans,gap,gap)!==at+gap-first;
                var parts=[{start:0,end:needle.length,after:after}];
                if(at<0 && body.indexOf(needle)<0 && e.label!=="移出原文")parts=changedParts(needle,after);
                for(var j=0;j<parts.length;j++){
                    var p=parts[j],from=first+p.start,to=first+p.end;
                    var pos=at>=0?at:liveOffset(base,body,spans,from,to);
                    if(occupied || pos<0 || body.slice(pos,pos+to-from)!==base.slice(from,to) ||
                       (base!==body && (!sameField(base,body,from,to,pos) || !sameOrder(base,body,from,to,pos)))){
                        var item=Number.isInteger(e.item)?e.item:i+1;
                        var line=point(base,from)[0]+1;
                        var cause=body.indexOf(needle)!==body.lastIndexOf(needle)?"在最新稿中无法唯一定位":"与最新稿冲突或无法安全定位";
                        reply({ok:false,error:"第 "+item+" 项（发送时第 "+line+" 行）"+cause+"。整轮未应用，你的编辑已保留。",
                            conflict:true,item:item,line:line});return;
                    }
                    mapped.push({start:pos,end:pos+to-from,after:p.after,label:typeof e.label==="string"?e.label:""});
                }
            }
            mapped.sort(function(a,b){return b.start-a.start || b.end-a.end;});
            var expected=body,boundary=body.length;
            for(var i=0;i<mapped.length;i++){
                var e=mapped[i];
                if(e.end>boundary || (i>0 && e.start===boundary)){reply({ok:false,error:"修改范围重叠，整轮未应用。"});return;}
                expected=expected.slice(0,e.start)+e.after+expected.slice(e.end);boundary=e.start;
            }
            if(!mapped.length){reply({ok:false,error:"本轮没有可应用的修改。"});return;}
            start=mapped[mapped.length-1].start;end=mapped[0].end;
            var replacement=expected.slice(start,expected.length-(body.length-end));
        } else if (direct) {
            var first=request.editRange[0],limit=request.editRange[1];
            if (!Number.isInteger(first) || !Number.isInteger(limit) || first<0 || first>=limit || limit>original.length) {
                reply({ok:false,error:"修改超出发送时附带的范围，未应用修改。"});return;
            }
            end=start+limit;
            start+=first;
        }
        if (editor.readOnly === true || (typeof editor.isReadOnly === "function" && editor.isReadOnly())) {
            reply({ok:false,error:"当前文稿处于只读状态，未应用修改。"});return;
        }
        if(!patchSet)var replacement=lf(request.replacement);
        var expected=body.slice(0,start)+replacement+body.slice(end);
        if (expected===body) {reply({ok:false,error:"文稿内容已与修改结果一致。"});return;}
        if(request.op==="validateEdit"){reply({ok:true,checked:true});return;}
        var actualEdits=patchSet?mapped:[{start:start,end:end,after:replacement}];
        var caret=offset(body,cursor.lineNumber(),cursor.columnNumber());
        if (caret<0) caret=start;
        var anchor=cursor.hasSelection()?offset(body,cursor.anchorLineNumber(),cursor.anchorColumnNumber()):caret;
        if (anchor<0) anchor=caret;
        var changes=cursorChanges(body,actualEdits,Math.min(caret,anchor),Math.max(caret,anchor));
        var a=point(body,start),b=point(body,end);
        // Use a separate document cursor for the one undoable transaction.
        var editCursor=new QDocumentCursor(editor.document(),a[0],a[1]);
        editCursor.select(a[0],a[1],b[0],b[1]);
        if (lf(editCursor.selectedText())!==body.slice(start,end)) {
            reply({ok:false,error:"无法选中本轮修改范围，未应用修改。"});return;
        }
        if (replacement.length===0) editCursor.removeSelectedText();
        else editCursor.replaceSelectedText(replacement);
        var actual=lf(editor.text());
        if (actual!==expected) {
            if (actual!==body) editor.undo();
            var restored=lf(editor.text())===body;
            if (restored) restoreCursor(editCursor,body,caret,anchor,[]);
            reply({ok:false,error:restored?"修改未通过编辑器核对，文稿保持原样。":"修改未通过核对，请检查编辑器内容。尚未保存。"});
            return;
        }
        restoreCursor(editCursor,actual,caret,anchor,changes);
        var result={ok:true,applied:true,start:start,end:end,documentBefore:body,documentAfter:actual,edits:actualEdits,
                    source:sourceState(file)};
        if (request.autoCompile) {
            try { result.build=buildContext(actual); } catch (ignored) {}
        }
        reply(result);
    } catch(error) {
        reply({ok:false,error:"当前编辑器暂不可用："+String(error)});
    }
})();
