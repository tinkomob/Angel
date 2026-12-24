import json,struct
from pathlib import Path
base=Path(__file__).resolve().parents[1]
header=b"ampf"+struct.pack("<I",4)+b"iiiimeta"+struct.pack("<II",4,0)+b"ptch"
doc=json.loads((base/"source/instrument.json").read_text(encoding="utf-8"))
p=doc['patcher']
entries={}; boxes=[]; lines=[]; params={}
p.update(is_mpe=1,rect=[70.,90.,908.,710.],openrect=[0.,0.,910.,169.],devicewidth=910.,openinpresentation=1,title='Angel',boxes=boxes,lines=lines,parameters=params,default_fontname='Arial')
def box(cls,r,ins=1,outs=(),show=False,**attrs):
 # Keep obj-19 retired so existing parameter IDs stay stable.
 number=len(boxes)+1
 i='obj-'+str(number if number<19 else number+1)
 obj=dict(id=i,maxclass=cls,numinlets=ins,numoutlets=len(outs),patching_rect=list(map(float,r)),**attrs)
 if outs:obj.update(outlettype=list(outs))
 if show:obj.update(presentation=1,presentation_rect=obj['patching_rect'])
 entries[i]=dict(box=obj)
 boxes.append(entries[i])
 return i
def wire(a,b,o=0,i=0):lines.append(dict(patchline=dict(source=[a,o],destination=[b,i])))
def new(t,x,y,w=100,ins=1,outs=('',)):return box('newobj',[x,y,w,21],ins,outs,text=t)
def msg(t,x,y,w=85):return box('message',[x,y,w,20],2,[''],text=t)
ink=[.89,.91,.93,1];dim=[.65,.69,.74,1];mint=[.50,.93,.81,1];bg=[.105,.115,.126,1];dark=[.058,.067,.077,1]
def panel(x,w,color):
 box('panel',[x,0,w,169],1,(),True,bgcolor=color,rounded=0,border=0,background=1)
panel(0,910,bg)
panel(334,202,[.145,.154,.165,1])
panel(678,74,[.145,.154,.165,1])
def label(t,x,y,w,c=dim,size=10,h=16,**kw):
 return box('comment',[x,y,w,h],1,(),True,text=t,textcolor=c,fontsize=float(size),fontname='Arial',**kw)
label('ANGEL',9,5,75,mint,14,21,fontface=1)
label('v25.1',75,8,42,dim)
timing=label('MIDI',118,7,121,mint,11,18,textjustification=1)
label('LYRICS',269,8,55)
label('TYPE',344,8,82,mint,10,fontface=1)
label('MODE',546,8,104,mint,10,fontface=1)
label('Enter to apply  /  Hyphen to split',10,103,176,dim,11)
label('Contour',344,62,88);label('Effort',436,62,94,varname='effortLabel')
label('Language',344,110,95);label('Phrasing',436,110,92)
label('Reset when clip ends',10,133,132,ink,11,20)
count=label('Preparing…',187,103,137,mint,11,18,textjustification=2)
box('panel',[12,29,310,71],1,(),True,bgcolor=dark,rounded=4,border=0,background=1)
def value(n,initial,kind,**extra):
 return dict(valueof=dict(parameter_longname=n,parameter_shortname=n,parameter_type=kind,parameter_initial=[initial],parameter_initial_enable=1,**extra))
lyric='I love you forever'
edit=box('textedit',[13,30,308,69],1,['','int','',''],True,text=lyric,varname='Lyrics',parameter_enable=1,parameter_mappable=0,saved_attribute_attributes=value('Lyrics',lyric,3,parameter_invisible=1),bgcolor=dark,textcolor=ink,fontsize=15.,fontname='Arial',keymode=1,rounded=4.,wordwrap=1)
params[edit]=['Lyrics','Lyrics',0]
engine=new('angelvoice25~',330,486,100,1,['signal','','',''])
wire(edit,engine)
overlay=box('jsui',[13,30,308,69],1,[],True,filename='angel-lyrics.js',ignoreclick=1,parameter_enable=0,border=0)
wire(engine,overlay,3)
typing=new('sel 13 10',140,196,74,3,['bang','bang',''])
editing=msg('editing',222,196)
wire(edit,typing,1);wire(typing,editing,2);wire(editing,overlay)
dsp=new('dspstate~',690,554,95,1,['int','float','int','int'])
off=new('sel 0',797,554,55,2,['bang',''])
clear=msg('activewords',790,590)
wire(dsp,off);wire(off,clear);wire(clear,overlay)
wire(engine,count,1);wire(engine,timing,2)
ready=new('live.thisdevice',16,185,102,1,['bang','int','int'])
wire(ready,edit)
bridge=new('js angel6.js',636,590,115,1,['',''])
init=msg('init',620,500)
wire(ready,init);wire(init,bridge);wire(bridge,engine);wire(bridge,edit,1)
dice=box('textbutton',[290,68,28,28],1,['','','int'],True,text='⚄',texton='⚄',mode=1,fontname='Segoe UI Symbol',fontsize=20.,bgcolor=dark,bgoncolor=dark,textcolor=mint,textoncolor=mint,rounded=4.,hint='Generate a random phrase')
roll=msg('roll',730,510)
wire(dice,roll);wire(roll,bridge)
def control(n,tag,x,y,w,init,items=None,tab=False):
 vi=len(params)
 if items:
  cls='live.tab' if tab else 'live.menu'
  attrs=value(n,init,2,parameter_enum=items,parameter_mmin=0.,parameter_mmax=float(len(items)-1),parameter_invisible=0)
  ex=dict(pictures=['']*len(items)) if tab else {}
  outs=['',''] if tab else ['','', '']
 else:
  cls='live.numbox';ex={}
  attrs=value(n,init,1,parameter_mmin=0.,parameter_mmax=100.,parameter_unitstyle=0)
  outs=['','']
 id=box(cls,[x,y,w,25 if tab else 21],1,outs,True,varname=n,parameter_enable=1,parameter_mappable=1,saved_attribute_attributes=attrs,fontsize=11.,**ex)
 params[id]=[n,n,0]
 pre=new('prepend '+tag,12+((vi-1)%5)*160,785 if tag in ('vocaltype','singer','expression') else 240+((vi-1)//5)*55,126)
 wire(id,pre);wire(pre,engine)
 return id
auto=control('Reset when clip ends','autoreset',145,130,86,1,['Off','On'],True)
voice=control('Personality','voice',438,30,86,0,['Male','Female','Large Male','Child','Giant Male','Mellow Female','Mellow Male','Crisp Male','The Fly','Robotoid','Martian','Colossus','Fast Fred','Old Woman','Munchkin','Troll','Nerd','Milktoast','Tipsy','Choirboy'])
style=control('Contour','style',346,81,84,2,['Natural','Monotone','Sung'])
effort=control('Effort','effort',438,81,86,0,['Normal','Breathy','Whispered'])
lang=control('Language','language',346,130,84,0,['English','Spanish'])
fit=control('Phrasing','fit',438,130,86,0,['Word','Fit','Syllable'])
def dial(name,y,init,lo,hi,unit,x):
 # Float with no steps gives Live a continuous full-range envelope.
 # For Glide the square curve also makes short glides easier to set.
 attrs=value(name,float(init),0,parameter_mmin=float(lo),parameter_mmax=float(hi),
             parameter_unitstyle=unit,parameter_steps=0,parameter_invisible=0,
             parameter_exponent=2. if name=='Glide' else 1.)
 obj=box('live.dial',[543 if name=="Glide" else 686,y,58,68],1,['',''],True,varname=name,parameter_enable=1,parameter_mappable=1,saved_attribute_attributes=attrs,fontsize=11.,showname=1,shownumber=1)
 params[obj]=[name,name,0]
 pre=new('prepend '+name.lower(),x,330,105)
 wire(obj,pre);wire(pre,engine)
 return obj
pitch=dial('Pitch',9,0,-24,24,7,130)
vol=dial('Volume',88,80,0,100,5,245)
mode=control('Mode','poly',548,29,118,0,['Mono','Poly'],True)
glide=dial('Glide',79,80,0,2000,2,576)
legatoLabel=label('Legato',603,79,64,ink,11,18,varname='legatoLabel',textjustification=1)
legato=control('Legato','legato',603,102,64,0,['Off','On'],True)
words=control('Words','different',548,102,118,0,['Same','Different'],True)
wordlabel=label('Chord words',546,79,120,ink,11,varname='wordLabel')
for i in [words,wordlabel]:entries[i]['box']['hidden']=1
defer=new('deferlow',12,637,74)
sel=new('sel 0 1',96,637,69,3,['bang','bang',''])
mono=msg('script hide Words, script hide wordLabel, script show Glide, script show Legato, script show legatoLabel',177,624,353)
poly=msg('script hide Glide, script hide Legato, script hide legatoLabel, script show wordLabel, script show Words',177,653,353)
patch=new('thispatcher',548,637,95,1,['',''])
wire(mode,defer);wire(defer,sel)
wire(sel,mono);wire(sel,poly,1)
wire(mono,patch);wire(poly,patch)
wire(ready,mode)
language=new('prepend language',717,412,124)
wire(lang,language);wire(language,bridge)
params['parameterbanks']={'0':dict(index=0,name='Angel',parameters=[voice,style,effort,lang,auto,fit,pitch,vol]),'1':dict(index=1,name='Voicing',parameters=[mode,glide,legato,words,'-','-','-','-'])}
params['inherited_shortname']=1
midi=new('midiin',12,343,60,1,['int'])
parse=new('t i',12,378,108,1,['int'])
notes=new('prepend midibyte',12,420,129)
wire(midi,parse);wire(parse,notes);wire(notes,engine)
clock=new('plugsync~',390,344,195,1,['int','int','int','float','','float','float','int','int'])
for o,tag,x in [(0,'running',320),(6,'beat',605)]:
 pre=new('prepend '+tag,x,420,112)
 if o==0:
  change=new('change',x,380)
  wire(clock,change,o);wire(change,pre)
 else:wire(clock,pre,o)
 wire(pre,engine)
out=new('plugout~',330,570,88,2,['signal','signal'])
wire(engine,out);wire(engine,out,0,1)
# Append the new IDs after the existing Live parameters.
label('VOICE',436,8,90,mint,10,fontface=1)
kind=control('Type','vocaltype',346,30,84,0,['Default','Modern'])
singer=control('Singer','singer',438,30,86,0,['TIGER (M)','LIEE (F)'])
expression=control('Expression','expression',438,81,86,0,['Normal','Soft','Power'])
expLabel=label('Expression',436,62,94,varname='expressionLabel')
for i in [singer,expression,expLabel]:entries[i]['box']['hidden']=1
params['parameterbanks']['1']['parameters'][4:7]=[kind,singer,expression]
later=new('deferlow',12,714,74)
switch=new('sel 0 1',96,714,69,3,['bang','bang',''])
classic=msg('script hide Singer, script hide Expression, script hide expressionLabel, script show Personality, script show Effort, script show effortLabel',177,704,420)
modern=msg('script hide Personality, script hide Effort, script hide effortLabel, script show Singer, script show Expression, script show expressionLabel',177,733,420)
wire(ready,kind);wire(kind,later);wire(later,switch)
wire(switch,classic);wire(switch,modern,1);wire(classic,patch);wire(modern,patch)
# Keep existing IDs and expose two independent automation lanes.
label('VOICE XY',762,7,90,mint,10,fontface=1)
pad=box('jsui',[764,28,134,92],1,['float','float'],True,filename='angel-xy.js',
        parameter_enable=0,border=0,hint='Left: dark / Right: bright. Up: more vibrato. Double-click to reset.')
axes=[]
for j,(name,tag,x) in enumerate([('Tone','tone',764),('Vibrato','vibrato',834)]):
 label(('X  ' if not j else 'Y  ')+name,x-2,121,68)
 attr=value(name,0.,0,parameter_mmin=-100.,parameter_mmax=100.,parameter_unitstyle=0,
            parameter_steps=0,parameter_invisible=0)
 axis=box('live.numbox',[x,138,64,19],1,['',''],True,varname=name,parameter_enable=1,
          parameter_mappable=1,saved_attribute_attributes=attr,fontsize=11.)
 axes.append(axis);params[axis]=[name,name,0]
 send=new('prepend '+tag,12+160*j,826,131)
 wire(pad,axis,j);wire(ready,axis);wire(axis,send);wire(send,engine);wire(send,pad)
params['parameterbanks']['2']=dict(index=2,name='Voice XY',parameters=axes+['-']*6)

# Advanced is a single overlay layer inside the fixed-height Live slot. Its
# native controls remain real Live parameters while the layer is hidden.
channel_options=['All']+[f'Ch {i}' for i in range(1,17)]
adv_children=[]
def adv_control(name,var,x,y,w,tag,index,note=False,shift=False,initial=-1):
 if note:
  attrs=value(name,initial,1,parameter_mmin=-1.,parameter_mmax=127.,parameter_unitstyle=8,parameter_steps=0,parameter_invisible=0)
  id=box('live.numbox',[x,y,w,28],1,['',''],True,varname=var,parameter_enable=1,parameter_mappable=1,saved_attribute_attributes=attrs,fontsize=12.,appearance=2,valuepopup=1,valuepopuplabel=3,hint='Drag to choose a MIDI note. Hold Shift for fine control. The minimum dash turns this trigger Off.')
 elif shift:
  attrs=value(name,initial,1,parameter_mmin=-24.,parameter_mmax=24.,parameter_unitstyle=7,parameter_steps=0,parameter_invisible=0)
  id=box('live.numbox',[x,y,w,28],1,['',''],True,varname=var,parameter_enable=1,parameter_mappable=1,saved_attribute_attributes=attrs,fontsize=12.,appearance=2,valuepopup=1,valuepopuplabel=3,hint='Transpose all trigger notes in semitones. Hold Shift while dragging for fine control.')
 else:
  attrs=value(name,0,2,parameter_enum=channel_options,parameter_mmin=0.,parameter_mmax=float(len(channel_options)-1),parameter_invisible=0)
  id=box('live.menu',[x,y,w,24],1,['','',''],True,varname=var,parameter_enable=1,parameter_mappable=1,saved_attribute_attributes=attrs,fontsize=11.)
 params[id]=[name,name,0]
 pre=new('prepend '+tag,12+180*(index%5),860+30*(index//5),131)
 wire(id,pre);wire(pre,engine)
 adv_children.append(id);return id
def adv_label(text,x,y,w,color=dim,size=10,h=17,**kw):
 id=label(text,x,y,w,color,size,h,**kw);adv_children.append(id);return id

# A full-size button is the opaque background and absorbs stray clicks so the
# covered main controls cannot react while Advanced is open.
advPanel=box('textbutton',[0,0,910,169],1,['','','int'],True,varname='advPanel',text='',texton='',mode=1,fontname='Arial',fontsize=10.,bgcolor=[.073,.082,.094,1],bgoncolor=[.073,.082,.094,1],textcolor=[.073,.082,.094,1],textoncolor=[.073,.082,.094,1],rounded=0,background=0)
adv_label('ADVANCED',18,9,135,mint,14,fontface=1,varname='advTitle',h=22)
adv_label('PHRASE PLAYBACK / MIDI TRIGGERS',154,13,325,size=10,varname='advSubtitle',color=mint)
adv_label('C3 = MIDI 60',644,13,150,size=10,varname='advInfo',textjustification=2)
advDone=box('textbutton',[806,8,84,24],1,['','','int'],True,varname='advDone',text='Done',texton='Done',mode=1,fontname='Arial',fontsize=11.,bgcolor=[.145,.154,.165,1],bgoncolor=[.145,.154,.165,1],textcolor=mint,textoncolor=mint,rounded=4.,hint='Close Advanced')
adv_children.append(advDone)
advSep=box('panel',[20,37,870,1],1,(),True,bgcolor=[.25,.27,.30,1],rounded=0,border=0,background=0,varname='advSep')
adv_children.append(advSep)
# Existing five controls are created first so their parameter IDs stay stable.
# Visual column positions are separate: column 1 is added below (Start over).
adv_cols=[
 ('RESTART NOTE','RestartNote','restartnote','Restart note',True,0,1,25,'Restarts the held word\nfrom its beginning.\nWhen silent: cues it.'),
 ('STOP NOTE','StopNote','stopnote','Stop note',True,1,2,26,'Silences all voices and\nreleases held notes.\nNot a sung note.'),
 ('PREVIOUS WORD','PrevNote','prevnote','Previous word note',True,2,3,27,'Moves the held note\nback one word. Wraps.\nWhen silent: cues it.'),
 ('NEXT WORD','NextNote','nextnote','Next word note',True,3,4,28,'Moves the held note on\none word. Wraps.\nWhen silent: cues it.'),
 ('MIDI CHANNEL','TriggerChannel','trigchannel','Trigger channel',False,4,6,0,'Listens for triggers on\nthis channel only.\nAll = every channel.')
]
for heading,var,tag,name,note,index,col,initial,hint in adv_cols:
 x=20+126*col
 adv_label(heading,x,45,120,size=9.5,color=mint,h=16,fontface=1,varname='adv'+var+'Label')
 adv_control(name,var,x,64 if note else 66,118,tag,index,note=note,initial=initial)
 adv_label(hint,x,97,120,size=9,color=dim,varname='adv'+var+'Hint',h=42)
adv_label("Base notes: C0, C#0, D0, D#0, E0  /  Global shift transposes all  /  Shift-drag = fine  /  C0 = MIDI 24",20,145,870,size=10,varname='advFooter',textjustification=1)

open_cmds=', '.join('script show '+entries[i]['box']['varname'] for i in adv_children+[advPanel])
close_cmds=', '.join('script hide '+entries[i]['box']['varname'] for i in adv_children+[advPanel])
openAdv=msg(open_cmds,12,900,680)
closeAdv=msg(close_cmds,12,932,680)
advOpen=box('textbutton',[236,131,94,23],1,['','','int'],True,varname='advOpen',text='Advanced',texton='Advanced',mode=1,fontname='Arial',fontsize=10.,bgcolor=[.125,.136,.15,1],bgoncolor=[.125,.136,.15,1],textcolor=mint,textoncolor=mint,rounded=4.,hint='Open Advanced phrase and MIDI controls')
wire(advOpen,openAdv);wire(openAdv,patch);wire(advDone,closeAdv);wire(closeAdv,patch)
# Append the two new controls after all existing boxes so old IDs and Live
# parameters remain untouched.
for heading,var,tag,name,note,shift,index,col,initial,hint in [
 ('START OVER','StartOverNote','startover','Start over note',True,False,5,0,24,'Starts the whole phrase\nagain at word one, then\ncontinues in order.'),
 ('GLOBAL SHIFT','TriggerShift','trigshift','Global shift',False,True,6,5,0,'Transposes all five\ntrigger notes. Shift-drag\nfor fine adjustment.')
]:
 x=20+126*col
 adv_label(heading,x,45,120,size=9.5,color=mint,h=16,fontface=1,varname='adv'+var+'Label')
 adv_control(name,var,x,64 if (note or shift) else 66,118,tag,index,note=note,shift=shift,initial=initial)
 adv_label(hint,x,97,120,size=9,color=dim,varname='adv'+var+'Hint',h=42)
entries[openAdv]['box']['text']=', '.join('script show '+entries[i]['box']['varname'] for i in adv_children+[advPanel])
entries[closeAdv]['box']['text']=', '.join('script hide '+entries[i]['box']['varname'] for i in adv_children+[advPanel])
for i in adv_children+[advPanel]:entries[i]['box']['hidden']=1
restart=next(i for i in adv_children if entries[i]['box'].get('varname')=='RestartNote')
starto=next(i for i in adv_children if entries[i]['box'].get('varname')=='StartOverNote')
stop=next(i for i in adv_children if entries[i]['box'].get('varname')=='StopNote')
prev=next(i for i in adv_children if entries[i]['box'].get('varname')=='PrevNote')
nextw=next(i for i in adv_children if entries[i]['box'].get('varname')=='NextNote')
shiftw=next(i for i in adv_children if entries[i]['box'].get('varname')=='TriggerShift')
channel=next(i for i in adv_children if entries[i]['box'].get('varname')=='TriggerChannel')
params['parameterbanks']['3']=dict(index=3,name='Advanced',parameters=[restart,stop,prev,nextw,channel,starto,shiftw,'-'])
# One-time migration from sets saved before trigger defaults existed. New
# parameters receive their defaults from Live, while old parameter IDs keep
# their stored "-" values; this stamp lets the load handler fill those once.
stamp=box('live.numbox',[8,8,72,20],1,['',''],False,varname='DefaultsVersion',parameter_enable=1,parameter_mappable=0,saved_attribute_attributes=value('Trigger defaults',0,1,parameter_mmin=0.,parameter_mmax=1.,parameter_unitstyle=0,parameter_steps=0,parameter_invisible=1),fontsize=8.,hidden=1)
params[stamp]=['Trigger defaults','Trigger defaults',0]
migrateSel=new('sel 0',660,1080,55,1,['bang','int'])
migrateTrig=new('t b b b b b b b',730,1080,170,1,['bang']*7)
migrateMsgs=[]
for k,t in enumerate(['1','25','24','26','27','28','0']):
 migrateMsgs.append(msg(t,800,1105+27*k,45))
 wire(migrateTrig,migrateMsgs[k],k)
wire(ready,stamp);wire(stamp,migrateSel);wire(migrateSel,migrateTrig)
wire(migrateMsgs[0],stamp)
for k,ctrl in enumerate([restart,starto,stop,prev,nextw,shiftw],1):
 wire(migrateMsgs[k],ctrl)
p['dependency_cache']=[dict(name='angel-xy.js',type='TEXT',patcherrelativepath='.',implicit=1),dict(name='angelvoice25~.mxe64',type='mx64'),dict(name='angel-lyrics.js',type='TEXT',patcherrelativepath='.',implicit=1),dict(name='angel6.js',type='TEXT',patcherrelativepath='.',implicit=1)]
# First in Max's box list is frontmost.
front=[entries[i] for i in adv_children]+[entries[advPanel],entries[dice],entries[overlay]]
boxes[:]=front+[b for b in boxes if b not in front]
byID={entry['box']['id']:entry['box'] for entry in boxes}
body=json.dumps(doc,ensure_ascii=False,indent=2).encode()+b'\n\0'
(base/'Angel.amxd').write_bytes(header+struct.pack('<I',len(body))+body)
if __name__=='__main__':
 for b in boxes:
  if 'presentation_rect' in b['box']:
   x,y,w,h=b['box']['presentation_rect'];assert x+w<=910 and y+h<=169
 for l in lines:
  for key in ['source','destination']:
   obj,idx=l['patchline'][key]
   assert idx<byID[obj]['numoutlets' if key=='source' else 'numinlets']
 print(len(boxes),'objects,',len(lines),'connections')
