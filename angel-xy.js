// Max jsui. Live owns the two parameter values and sends automation back here.
autowatch = 0;
inlets = 1;
outlets = 2;
mgraphics.init();
mgraphics.relative_coords = 0;
mgraphics.autofill = 0;
var horizontal = 0, vertical = 0, inset = 8;
function clamp(v) { return Math.min(100, Math.max(-100, v)); }
function tone(v) { horizontal = clamp(v); mgraphics.redraw(); }
function vibrato(v) { vertical = clamp(v); mgraphics.redraw(); }
function moveToPad(x, y) {
    var w = box.rect[2]-box.rect[0], h = box.rect[3]-box.rect[1];
    horizontal = clamp(200*(x-inset)/(w-2*inset)-100);
    vertical = clamp(100-200*(y-inset)/(h-2*inset));
    outlet(0,horizontal);
    outlet(1,vertical);
    mgraphics.redraw();
}
function onclick(x,y) { moveToPad(x,y); }
function ondrag(x,y,button) { if (button) moveToPad(x,y); }
function ondblclick() { moveToPad((box.rect[2]-box.rect[0])/2,(box.rect[3]-box.rect[1])/2); }
function paint() {
    var g=mgraphics, w=box.rect[2]-box.rect[0], h=box.rect[3]-box.rect[1];
    var x=w/2+horizontal*(w-2*inset)/200, y=h/2-vertical*(h-2*inset)/200;
    g.set_source_rgba(.058,.067,.077,1);
    g.rectangle(0,0,w,h); g.fill();
    g.set_line_width(1);
    for (var i=1;i<4;i++) {
        g.set_source_rgba(.62,.72,.76,i===2?.32:.12);
        var a=inset+(w-2*inset)*i/4, b=inset+(h-2*inset)*i/4;
        g.move_to(a,0); g.line_to(a,h); g.move_to(0,b); g.line_to(w,b); g.stroke();
    }
    g.set_source_rgba(.50,.93,.81,.45);
    g.move_to(0,y); g.line_to(w,y); g.move_to(x,0); g.line_to(x,h); g.stroke();
    g.set_source_rgba(.50,.93,.81,.19);
    g.ellipse(x-8,y-8,16,16); g.fill();
    g.set_source_rgba(.50,.93,.81,1);
    g.ellipse(x-4,y-4,8,8); g.fill();
}
