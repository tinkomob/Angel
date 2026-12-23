const fs=require("fs"),vm=require("vm"),assert=require("node:assert/strict");
let drawn=[],size=15,lit=false;
const g={init(){},redraw(){},select_font_face(){},set_font_size(n){size=n},text_measure(s){return [size*.5*s.length, size]},set_source_rgba(r){lit=r===.04},rectangle(){},rectangle_rounded(){},fill(){},move_to(){},show_text(s){if(lit)drawn.push(s)}};
const c={mgraphics:g,box:{rect:[0,0,308,69]}};
vm.createContext(c);vm.runInContext(fs.readFileSync("angel-lyrics.js","utf8"),c);
function expect(...words){drawn=[];c.paint();assert.deepEqual(drawn,words)}
c.lyrics("one two two three",0,1,2,3);
c.activewords(1,2);expect("two","two");
c.activewords(2);expect("two");
c.activewords();expect();
c.lyrics("mi corazón, canta-otra vez",0,1,2,3,4);c.activewords(1,3);expect("corazón","otra");
c.editing();expect();
const tokens=Array.from({length:100},(_,i)=>"word"+i);
c.lyrics(tokens.join(" "),...tokens.map((_,i)=>i));c.activewords(0,50,98);expect("word0","word50","word98");
c.activewords(99);expect("word99");
console.log("PASS: drawing repeated words, Spanish, hyphens, editing, long text and separated Poly highlights");
