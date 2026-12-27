// Exercise the shipped host script, including exact diff limits and atomic conflict handling.
const fs=require('node:fs'),vm=require('node:vm'),assert=require('node:assert/strict');
const source=fs.readFileSync('native/host_bridge.js','utf8');
const first=source.indexOf('function unchangedSpans('),last=source.indexOf('function fieldEdge(',first);
assert(first>=0&&last>first);
const diff=vm.runInNewContext('('+source.slice(first,last)+')');
let seed=1923;
function random(n){seed=(seed*1664525+1013904223)>>>0;return seed%n;}
for(let trial=0;trial<350;trial++){
    let a='',b='';for(let i=0;i<180;i++)a+='abc甲乙\n'[random(6)];b=a;
    for(let i=0;i<5;i++){const at=random(b.length);b=b.slice(0,at)+['new','',':','\n中文'][random(4)]+b.slice(at+random(4));}
    const spans=diff(a,b);assert.ok(spans);
    let oldEnd=0,newEnd=0;
    for(const [start,end,at] of spans){
        assert.ok(start>=oldEnd&&at>=newEnd&&end>start);
        assert.equal(a.slice(start,end),b.slice(at,at+end-start));oldEnd=end;newEnd=at+end-start;
    }
}
function apply(base,body,edits,initialPosition=0,initialAnchor=initialPosition){
    const originalBody=body,channel={statusTip:JSON.stringify({op:'apply',requestId:'test',context:{scope:'document',file:'copy.tex',text:base},edits})};
    let undoCount=0;
    function offset(line,col){return body.split('\n').slice(0,line).reduce((n,s)=>n+s.length+1,0)+col;}
    function point(at){const lines=body.slice(0,at).split('\n');return [lines.length-1,lines.at(-1).length];}
    function makeCursor(position,anchor){
        const first=()=>Math.min(position,anchor), last=()=>Math.max(position,anchor);
        const replace=value=>{
            const at=first();
            body=body.slice(0,at)+value+body.slice(last());
            anchor=at;position=at+value.length;
        };
        return {
            select:(a,b,c,d)=>{anchor=offset(a,b);position=offset(c,d);},
            moveTo:(line,col)=>{anchor=position=offset(line,col);},
            lineNumber:()=>point(position)[0],columnNumber:()=>point(position)[1],
            anchorLineNumber:()=>point(anchor)[0],anchorColumnNumber:()=>point(anchor)[1],
            startLineNumber:()=>point(first())[0],startColumnNumber:()=>point(first())[1],
            endLineNumber:()=>point(last())[0],endColumnNumber:()=>point(last())[1],
            hasSelection:()=>position!==anchor,selectedText:()=>body.slice(first(),last()),
            removeSelectedText:()=>replace(''),replaceSelectedText:replace,
            positions:()=>[position,anchor],
        };
    }
    const cursor=makeCursor(initialPosition,initialAnchor);
    const sandbox={app:{getManagedAction:()=>channel,getCurrentFileName:()=> 'copy.tex'},registerAsBackgroundScript:()=>{},
        editor:{text:()=>body,document:()=>({}),undo:()=>{body=originalBody;undoCount++;}},cursor,
        QDocumentCursor:function(){return makeCursor(0,0);}};
    vm.runInNewContext(source,sandbox,{timeout:2500});
    return {body,reply:JSON.parse(channel.toolTip),undoCount,
            selection:sandbox.cursor.selectedText(),positions:sandbox.cursor.positions()};
}
const base='Intro\nProof one.\nMiddle text.\nProof two.\nAppendix\nAnchor.';
const edits=[{start:base.indexOf('Proof one.'),end:base.indexOf('Proof one.')+10,after:''},
             {start:base.indexOf('Anchor.'),end:base.length,after:'Anchor.\nProof one.'}];
const waiting=base.replace('Middle text.','Middle text. Extra user edit.').replace('Intro','Intro changed');
let result=apply(base,waiting,edits);
assert.equal(result.reply.ok,true);
assert.equal(result.body,waiting.replace('Proof one.','').replace('Anchor.','Anchor.\nProof one.'));
assert.equal(result.reply.documentAfter,result.body);
result=apply(base,base.replace('Proof one.','User proof.'),edits);
assert.equal(result.reply.ok,false);assert.equal(result.reply.conflict,true);
assert.equal(result.body,base.replace('Proof one.','User proof.'));
result=apply(base,base.replace('Proof one.','Proof new one.'),edits);
assert.equal(result.reply.ok,false);assert.equal(result.body,base.replace('Proof one.','Proof new one.'));
const duplicates='Heading A\nSame.\nHeading B\nSame.\nFooter';
const target=duplicates.lastIndexOf('Same.');
result=apply(duplicates,'User intro.\n'+duplicates,[{start:target,end:target+5,after:'Changed.'}]);
assert.equal(result.reply.ok,true);assert.equal(result.body,'User intro.\nHeading A\nSame.\nHeading B\nChanged.\nFooter');
result=apply(base,base,[{start:0,end:8,after:'X'},{start:2,end:10,after:'Y'}]);
assert.equal(result.reply.ok,false);assert.equal(result.body,base);
const adjacent='Start\nSame.\nSame.\nEnd',deleted='Start\nSame.\nEnd';
result=apply(adjacent,deleted,[{start:6,end:11,after:'Changed.'}]);
assert.equal(result.reply.ok,false);assert.equal(result.body,deleted);
assert.equal(diff('a'.repeat(1500),'b'.repeat(1500)),null);

const manuscript='First\nAlpha\nMiddle marker\nBeta\nLast';
const alpha=manuscript.indexOf('Alpha'),beta=manuscript.indexOf('Beta'),middle=manuscript.indexOf('Middle');
const markerLength='Middle marker'.length;
const grow={start:alpha,end:alpha+5,after:'New line\nAlpha'};
const change={start:beta,end:beta+4,after:'Second'};
result=apply(manuscript,manuscript,[grow],manuscript.indexOf('Last'));
assert.equal(result.reply.source.scope,'document');
assert.deepEqual(result.positions,[result.body.indexOf('Last'),result.body.indexOf('Last')]);
assert.equal(result.selection,'');
result=apply(manuscript,manuscript,[grow,change],middle,middle+markerLength);
assert.equal(result.reply.source.scope,'selection');
assert.equal(result.selection,'Middle marker');
assert.deepEqual(result.positions,[result.body.indexOf('Middle'),result.body.indexOf('Middle')+markerLength]);
result=apply(manuscript,manuscript,[change],beta+4,beta);
assert.equal(result.reply.source.scope,'document');
assert.equal(result.selection,'');
assert.deepEqual(result.positions,[beta+6,beta+6]);
result=apply(manuscript,manuscript,[{start:alpha,end:beta+4,after:'A\nMiddle marker\nB'}],middle+markerLength,middle);
assert.equal(result.selection,'Middle marker');
assert.deepEqual(result.positions,[result.body.indexOf('Middle')+markerLength,result.body.indexOf('Middle')]);
result=apply(manuscript,manuscript,[grow],alpha+5,alpha);
assert.equal(result.selection,'Alpha');
assert.deepEqual(result.positions,[result.body.indexOf('Alpha')+5,result.body.indexOf('Alpha')]);
result=apply(manuscript,manuscript,[{start:beta,end:beta+4,after:''}],beta+2);
assert.equal(result.selection,'');
assert.deepEqual(result.positions,[beta,beta]);
console.log(JSON.stringify({passed:true,randomDiffCases:350,bridgeCases:7,cursorCases:6,boundedLargeRewrite:true}));
