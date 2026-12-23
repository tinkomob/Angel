// Playback layer above the native textedit. The dice and the editor remain clickable.
autowatch = 0;
inlets = 1;
outlets = 0;
mgraphics.init();
mgraphics.relative_coords = 0;
mgraphics.autofill = 0;
var line = "", tokenMap = [], held = [], typing = false;
function lyrics(value) {
    var text = String(value);
    if (text !== line) held = [];
    line = text;
    tokenMap = Array.prototype.slice.call(arguments, 1);
    typing = false;
    mgraphics.redraw();
}
function editing() {
    typing = true;
    mgraphics.redraw();
}
function activewords() {
    held = Array.prototype.slice.call(arguments);
    mgraphics.redraw();
}
function paint() {
    if (typing || !held.length || !line.length) return;
    var g = mgraphics, w = box.rect[2]-box.rect[0], h = box.rect[3]-box.rect[1];
    var lit = {}, i;
    for (i=0;i<held.length;i++) if (held[i]<tokenMap.length) lit[tokenMap[held[i]]]=true;
    // Match the native engine's punctuation rules, including hyphens and Latin-1.
    var parts=line.match(/[A-Za-z0-9'\u0080-\uFFFF]+|\s+|[^A-Za-z0-9'\s\u0080-\uFFFF]+/g) || [];
    g.select_font_face("Arial","normal","normal");
    var size=15, runs, row, focus, top, bottom, height, rows;
    do {
        g.set_font_size(size);
        var x=4, token=-1;
        runs=[]; row=0; top=1e6; bottom=-1; focus=0;
        height=Math.ceil(size*1.35); rows=Math.max(1,Math.floor((h-3)/height));
        for(i=0;i<parts.length;i++){
            var s=parts[i], word=/^[A-Za-z0-9'\u0080-\uFFFF]/.test(s);
            if(word) token++;
            if(/^\s/.test(s)){x+=g.text_measure(" ")[0];continue;}
            var width=g.text_measure(s)[0];
            if(x>4 && x+width>w-36){row++;x=4;}
            var on=word && !!lit[token];
            if(on){top=Math.min(top,row);bottom=row;focus=row;}
            runs.push({x:x,r:row,s:s,on:on,width:width});
            x+=width;
        }
        if(bottom-top<rows || size<=11)break;
        size-=2;
    } while(true);
    if(bottom<0)return;
    var first=Math.max(0,focus-rows+1);
    // When sustained voices span distant lines, keep each active line in view.
    var visible={}, used=0, compact=bottom-top>=rows;
    if(compact){
        for(i=0;i<runs.length;i++) if(runs[i].on && visible[runs[i].r]===undefined)
            visible[runs[i].r]=used++;
    }
    g.set_source_rgba(.058,.067,.077,1);
    g.rectangle(1,1,w-2,h-2);g.fill();
    for(i=0;i<runs.length;i++){
        var run=runs[i],slot=compact?visible[run.r]:run.r-first;
        if(slot===undefined || slot<0 || slot>=rows)continue;
        var y=3+slot*height;
        if(run.on){
            g.set_source_rgba(.50,.93,.81,1);
            g.rectangle_rounded(run.x-1.6,y,run.width+3.2,height-1,4,4);
            g.fill();
            g.set_source_rgba(.04,.12,.12,1);
        }else g.set_source_rgba(.89,.91,.93,1);
        g.move_to(run.x,y+size);
        g.show_text(run.s);
    }
}
