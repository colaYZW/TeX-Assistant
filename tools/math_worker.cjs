// Offline TeX -> SVG only. No document, network, shell, or Codex access.
const {mathjax} = require('../vendor/mathjax/js/mathjax.js');
const {TeX} = require('../vendor/mathjax/js/input/tex.js');
const {SVG} = require('../vendor/mathjax/js/output/svg.js');
const {liteAdaptor} = require('../vendor/mathjax/js/adaptors/liteAdaptor.js');
const {RegisterHTMLHandler} = require('../vendor/mathjax/js/handlers/html.js');
for (const [folder, name] of Object.entries({base:'Base', ams:'Ams', newcommand:'Newcommand',
    configmacros:'ConfigMacros', color:'Color', boldsymbol:'Boldsymbol', mathtools:'Mathtools',
    bbox:'Bbox', cancel:'Cancel'})) {
    require(`../vendor/mathjax/js/input/tex/${folder}/${name}Configuration.js`);
}
const adaptor = liteAdaptor();
RegisterHTMLHandler(adaptor);
const packages = ['base','ams','newcommand','configmacros','color','boldsymbol','mathtools','bbox','cancel'];
const outputJax = new SVG({fontCache:'none'});
const lines = require('node:readline').createInterface({input:process.stdin, crlfDelay:Infinity});
lines.on('line', line => {
    let request;
    try {
        request = JSON.parse(line);
        if (typeof request.tex !== 'string' || request.tex.length > 8192) throw Error('Formula too long');
        // Keep definitions local to this formula, including new commands in historical replies.
        const input = new TeX({packages,maxBuffer:8192,maxMacros:1000});
        const document = mathjax.document('', {InputJax:input, OutputJax:outputJax});
        const output = adaptor.outerHTML(document.convert(request.tex, {display:!!request.display, em:16, ex:8}));
        const svg = output.slice(output.indexOf('<svg'), output.lastIndexOf('</svg>')+6);
        if (!svg || svg.includes('data-mml-node="merror"')) throw Error('Unsupported or incomplete formula');
        const width = /\bwidth="([\d.]+)ex"/.exec(svg);
        const height = /\bheight="([\d.]+)ex"/.exec(svg);
        const descent = /vertical-align:\s*(-?[\d.]+)ex/.exec(svg);
        if (!width || !height) throw Error('Missing formula size');
        process.stdout.write(JSON.stringify({id:request.id,svg,widthEx:+width[1],heightEx:+height[1],
            descentEx:descent ? Math.max(0,-Number(descent[1])) : 0})+'\n');
    } catch (error) {
        process.stdout.write(JSON.stringify({id:request?.id,error:String(error.message)})+'\n');
    }
});
