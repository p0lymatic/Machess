from pathlib import Path
import io,json,math,random,subprocess
import cairosvg
from PIL import Image,ImageDraw,ImageFont,ImageFilter
R=Path(__file__).parent
SOURCE=Path('/home/aleph/projects/maemo-lichess/data/pieces/classic-bk.svg')
S=144; W=384; H=500; FPS=30; PERIOD=3.0
king=Image.open(io.BytesIO(cairosvg.svg2png(url=str(SOURCE),output_width=S,output_height=S))).convert('RGBA')
font='/usr/share/fonts/truetype/dejavu/DejaVuSansCondensed.ttf'
label=ImageFont.truetype(font,25);small=ImageFont.truetype(font,17)
labels=['01 / Фарфор','02 / Пиксели','03 / Тяжёлый раскол']
notes=['Небольшие неровные осколки','Мелкие фрагменты с разлётом','Несколько крупных частей']
origin=(120,198)
rng=random.Random(717)
# Partition exact source pixels: no procedural replacement of the king artwork.
def parts(assign):
 layers={}
 for y in range(S):
  for x in range(S):
   pixel=king.getpixel((x,y))
   if pixel[3]:
    ident=assign(x,y)
    if ident not in layers:layers[ident]=Image.new('RGBA',(S,S))
    layers[ident].putpixel((x,y),pixel)
 out=[]
 for ident,layer in layers.items():
  box=layer.getbbox();piece=layer.crop(box);cx=(box[0]+box[2])/2;cy=(box[1]+box[3])/2
  out.append({'image':piece,'center':(cx,cy),'seed':rng.uniform(-1,1),'twist':rng.uniform(-1,1)})
 return out
seeds=[(72,25),(52,50),(91,53),(37,76),(72,78),(108,76),(43,111),(74,110),(103,111)]
shards=parts(lambda x,y:min(range(len(seeds)),key=lambda i:(x-seeds[i][0])**2+(y-seeds[i][1])**2))
voxels=parts(lambda x,y:(x//12,y//12))
def bands(x,y):
 if y<45:return 0
 if y<93:return 1 if x<72 else 2
 if y<114:return 3
 return 4
heavy=parts(bands)
styles=[shards,voxels,heavy]
# Exact source alpha must survive partition without dropped/duplicated pixels.
for chunks in styles:
 reconstructed=Image.new('RGBA',(S,S))
 for p in chunks:
  cx,cy=p['center'];im=p['image'];reconstructed.alpha_composite(im,(round(cx-im.width/2),round(cy-im.height/2)))
 assert reconstructed.tobytes()==king.tobytes()

def frame(which,t):
 im=Image.new('RGBA',(W,H),'#151515');d=ImageDraw.Draw(im)
 d.text((20,18),labels[which],font=label,fill='#ededed');d.text((20,53),notes[which],font=small,fill='#aaa')
 # The board is intentionally a magnified motion study, not a complete position.
 for y in range(3):
  for x in range(3):
   x0=12+x*120;y0=92+y*120
   d.rectangle((x0,y0,x0+119,y0+119),fill='#d6d6bd' if (x+y)%2==0 else '#7c8765')
 tint=Image.new('RGBA',(120,120),'#ba635a');tint.putalpha(78);im.alpha_composite(tint,(132,212))
 d=ImageDraw.Draw(im);d.text((20,472),'МАТ · крупный план · эскиз движения',font=small,fill='#aaa')
 if t<.65:
  # Very short anticipation at the square, no screen shake.
  shake=math.sin((t-.52)*140)*1.4 if t>.52 else 0
  im.alpha_composite(king,(origin[0]+round(shake),origin[1]))
 else:
  elapsed=t-.65;u=min(1,elapsed/(1.15 if which!=2 else 1.3))
  fade=1 if u<.76 else max(0,(1-u)/.24)
  for p in styles[which]:
   cx,cy=p['center'];j=p['seed'];twist=p['twist']
   if which==0:
    dx=((cx-72)*.9+j*18)*(1-(1-u)**2)
    dy=-27*math.sin(math.pi*u)+86*u*u
    angle=twist*115*u;scale=1
   elif which==1:
    dx=((cx-72)*1.5+j*36)*(1-(1-u)**3)
    dy=(-48+j*26)*u+136*u*u
    angle=twist*200*u;scale=1-.20*u
   else:
    dx=((cx-72)*.65+j*8)*u
    fall=min(1,u/.75);dy=76*fall*fall
    if u>.75:dy-=8*math.exp(-12*(u-.75))*abs(math.sin((u-.75)*24))
    angle=twist*(80 if cy<95 else 25)*u;scale=1
   spr=p['image']
   if scale!=1:spr=spr.resize((max(1,round(spr.width*scale)),max(1,round(spr.height*scale))),Image.Resampling.BICUBIC)
   if angle:spr=spr.rotate(angle,resample=Image.Resampling.BICUBIC,expand=True)
   if fade<1:spr.putalpha(spr.getchannel('A').point(lambda a:round(a*fade)))
   target=(round(origin[0]+cx+dx-spr.width/2),round(origin[1]+cy+dy-spr.height/2))
   # Cached shape alpha gives a cheap contact shadow; no extra texture/sparks.
   shadow=Image.new('RGBA',spr.size,(0,0,0,0));shadow.putalpha(spr.getchannel('A').point(lambda a:round(a*.22)))
   im.alpha_composite(shadow,(target[0]+3,target[1]+5));im.alpha_composite(spr,target)
 return im.convert('RGB')

# Deliver actual rendered motion. This is an offline animation design study,
# not a screen recording or proof of native device performance.
video=R/'comparison.mp4'
cmd=['ffmpeg','-hide_banner','-loglevel','error','-y','-f','rawvideo','-pix_fmt','rgb24','-s',f'{W*3}x{H}','-r',str(FPS),'-i','pipe:0','-an','-c:v','libx264','-preset','fast','-crf','19','-pix_fmt','yuv420p','-movflags','+faststart',str(video)]
p=subprocess.Popen(cmd,stdin=subprocess.PIPE)
try:
 for n in range(round(FPS*PERIOD*2)):
  t=(n/FPS)%PERIOD
  canvas=Image.new('RGB',(W*3,H))
  for style in range(3):canvas.paste(frame(style,t),(style*W,0))
  p.stdin.write(canvas.tobytes())
finally:p.stdin.close()
assert p.wait()==0
for i,name in enumerate(['01-porcelain','02-pixels','03-heavy']):
 subprocess.run(['ffmpeg','-hide_banner','-loglevel','error','-y','-i',str(video),'-vf',f'crop={W}:{H}:{i*W}:0','-an','-c:v','libx264','-preset','fast','-crf','18','-pix_fmt','yuv420p','-movflags','+faststart',str(R/(name+'.mp4'))],check=True)
 frame(i,1.05).save(R/(name+'.png'))
poster=Image.new('RGB',(W*3,H*2))
for i in range(3):
 poster.paste(frame(i,.2),(i*W,0));poster.paste(frame(i,1.05),(i*W,H))
poster.save(R/'variants.png')
manifest={'kind':'offline motion design study, not native app footage','fps':FPS,'duration_seconds':PERIOD*2,'pieces':[len(x) for x in styles],'source':str(SOURCE),'files':['comparison.mp4','01-porcelain.mp4','02-pixels.mp4','03-heavy.mp4'],'partition_test':'exact RGBA reconstruction PASS'}
(R/'manifest.json').write_text(json.dumps(manifest,ensure_ascii=False,indent=2))
print(json.dumps(manifest,ensure_ascii=False))
