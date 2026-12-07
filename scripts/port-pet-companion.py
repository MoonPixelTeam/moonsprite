"""Convert the bundled extension's data operations to native host APIs.

Business rules remain the actual legacy manager/runtime sources. This is a
build-resource conversion, not an app release or an HTML compatibility layer.
"""
from pathlib import Path
import argparse
import json
import zipfile


def once(source, old, new):
    if source.count(old) != 1:
        raise ValueError(f'Legacy pet adapter anchor drifted: {old[:85]}')
    return source.replace(old, new, 1)


def region(source, start, end, replacement):
    if source.count(start) != 1 or source.count(end) != 1:
        raise ValueError(f'Legacy pet adapter region drifted: {start}')
    a, b = source.index(start), source.index(end)
    if b <= a:
        raise ValueError('Invalid pet adapter source order')
    return source[:a] + replacement + '\n' + source[b:]


def manager(source):
    source = region(source, 'const loadSheetUrl=', 'const decodeImage=', """const loadSheetUrl=async pet=>{if(pet.source==='builtin'){const bytes=await moonsprite.resources.read('sprite');return{url:'data:image/png;base64,'+moonsprite.encoding.toBase64(new Uint8Array(bytes)),revoke:false}}const dataUrl=await spriteRead(pet.spriteKey||pet.id);if(typeof dataUrl!=='string')throw new Error(t('宠物素材已丢失：{name}',{name:pet.name}));return{url:dataUrl,revoke:false}};""")
    source = region(source, 'const decodeImage=', 'const MAX_EDGE=', """const decodeImage=async src=>{const size=await moonsprite.images.inspect(src);return{src,width:size.width,height:size.height,naturalWidth:size.width,naturalHeight:size.height}};
""")
    # decodeImage is the last shared declaration before the manager source.
    source = region(source, 'const MAX_EDGE=', '// Slots follow', """const decodeNative=async(bytes,animated)=>{const image=await moonsprite.images.decode(moonsprite.encoding.toBase64(bytes),animated);return{sheet:{src:image.src,width:image.frameWidth,height:image.frameHeight*image.frameCount,frameHeight:image.frameHeight},durations:image.durations}};
const decodeGif=bytes=>decodeNative(bytes,true);
const decodeStill=bytes=>decodeNative(bytes,false);
const sliceSheet=(surface,frameCount)=>({dataUrl:surface.src,frameWidth:surface.width,frameHeight:surface.height/frameCount,frameCount});
""")
    source = region(source, 'const previewSprite=', 'const animationSlots=', """const previewSprite=(image,target)=>moonsprite.images.preview({src:image.src,frameWidth:target.frameWidth,frameHeight:target.frameHeight,frames:target.animations?.IDLE?.length?target.animations.IDLE:target.idleFrames?.length?target.idleFrames:Array.from({length:target.frameCount},(_,i)=>i),mirrored:target.mirrored===true});""")
    source = region(source, 'const combineAnimations=', 'const animationMap=', """const combineAnimations=async parts=>{const sources=[],indices=new Map();const input=parts.map(part=>{if(!indices.has(part.sheet.src)){indices.set(part.sheet.src,sources.length);sources.push(part.sheet.src)}return{source:indices.get(part.sheet.src),frameWidth:part.sheet.width,frameHeight:part.sheet.frameHeight||part.sheet.height/part.durations.length,frames:part.sheet.frames||part.durations.map((_,i)=>i)}});const composed=await moonsprite.images.compose(input,sources);const animations=Object.create(null),durations=[];let offset=0;for(const part of parts){animations[part.name]=part.durations.map((_,i)=>offset+i);offset+=part.durations.length;durations.push(...part.durations)}return{sheet:{src:composed.src,width:composed.frameWidth,height:composed.frameHeight*composed.frameCount},animations,durations}};""")
    source = region(source, ' const oldParts=[];', ' const uploaded=[];', """ const oldParts=[];
 if(target.frameCount){const loaded=await loadSheetUrl(target);for(const [name,frames] of Object.entries(animationMap(target))){if(name===clearName||names.includes(name)||!frames.length)continue;oldParts.push({name,sheet:{src:loaded.url,width:target.frameWidth,height:target.frameHeight*frames.length,frameHeight:target.frameHeight,frames},durations:frames.map(frame=>target.durations?.[frame]||125)})}}
""")
    source = once(source, 'const combined=combineAnimations(parts)', 'const combined=await combineAnimations(parts)')
    source = once(source, 'const validatePetPackage=data=>{', 'const validatePetPackage=async data=>{')
    source = once(source, '!/^[A-Za-z0-9+/]+={0,2}$/.test(data.sprite.slice(22))', '!(await validSpriteBase64(data.sprite.slice(22)))')
    source = once(source, ' validatePetPackage({...data,sprite});', ' await validatePetPackage({...data,sprite});')
    source = once(source, 'const parsed=validatePetPackage(data),meta=', 'const parsed=await validatePetPackage(data),meta=')
    source = region(source, 'const packageCrypto=', 'const exportPetPackage=', """const bytesToBase64=bytes=>moonsprite.encoding.toBase64(bytes);
const base64ToBytes=value=>moonsprite.encoding.fromBase64(value);
const packageCrypto=async(mode,value,iv)=>base64ToBytes(await moonsprite.crypto[mode==='encrypt'?'aesGcmEncrypt':'aesGcmDecrypt']({key:bytesToBase64(PACKAGE_KEY),iv:bytesToBase64(iv),data:bytesToBase64(value)}));
""")
    source = once(source, "const iv=crypto.getRandomValues(new Uint8Array(12))", "const iv=base64ToBytes(await moonsprite.crypto.randomBytes(12))")
    source = once(source, "let binary='';for(const byte of bytes)binary+=String.fromCharCode(byte);sprite='data:image/png;base64,'+btoa(binary)", "sprite='data:image/png;base64,'+bytesToBase64(new Uint8Array(bytes))")
    source = once(source, "const binary=atob(data.sprite.slice(22)),bytes=Uint8Array.from(binary,c=>c.charCodeAt(0));", "const bytes=moonsprite.encoding.fromBase64(data.sprite.slice(22));")
    source = once(source, "new TextDecoder('utf-8',{fatal:true}).decode(new Uint8Array(files[0].bytes))", "moonsprite.encoding.decodeUtf8(new Uint8Array(files[0].bytes))")
    source = source.replace('new TextEncoder().encode(', 'moonsprite.encoding.encodeUtf8(')
    source = once(source, 'files[0].bytes.some(n=>!Number.isInteger(n)||n<0||n>255)', 'await invalidPackageBytes(files[0].bytes)')
    source = once(source, 'moonsprite.encoding.decodeUtf8(new Uint8Array(files[0].bytes))', 'moonsprite.encoding.decodeUtf8(await packageByteView(files[0].bytes))')
    source = once(source, 'const file=files[index],bytes=new Uint8Array(file.bytes)', 'const file=files[index],bytes=await packageByteView(file.bytes)')
    source = once(source, 'Array.from(moonsprite.encoding.encodeUtf8(JSON.stringify(data)))', 'await packageBytes(JSON.stringify(data))')
    source = once(source, 'const importPetPackage=', """const validSpriteBase64=async value=>{let end=value.length;for(let i=0;i<2&&value[end-1]==='=';i++)end--;if(!end)return false;for(let offset=0;offset<end;offset+=1024){if(!/^[A-Za-z0-9+/]+$/.test(value.slice(offset,Math.min(end,offset+1024))))return false;await Promise.resolve()}return true};
const invalidPackageBytes=async bytes=>{for(let offset=0;offset<bytes.length;offset+=1024){for(let i=offset;i<Math.min(bytes.length,offset+1024);i++)if(!Number.isInteger(bytes[i])||bytes[i]<0||bytes[i]>255)return true;await Promise.resolve()}return false};
const packageByteView=async bytes=>{const output=new Uint8Array(bytes.length);await Promise.resolve();for(let offset=0;offset<bytes.length;offset+=1024){for(let i=offset;i<Math.min(bytes.length,offset+1024);i++)output[i]=bytes[i];await Promise.resolve()}return output};
const packageBytes=async text=>{const bytes=moonsprite.encoding.encodeUtf8(text),result=new Array(bytes.length);await Promise.resolve();for(let offset=0;offset<bytes.length;offset+=1024){for(let i=offset;i<Math.min(bytes.length,offset+1024);i++)result[i]=bytes[i];await Promise.resolve()}return result};
const importPetPackage=""")

    # Keep legacy control IDs and business actions while using native compact
    # rows for the manager summary, action groups and condition editor.
    source = region(source, " const sidebar=", " const nodes=", r""" const row=(id,children,align)=>({id,type:'row',compact:true,children,align});
 const sidebar=[];
 for(const pet of pets)sidebar.push({id:'edit-'+pet.id,type:'choice',compact:true,label:pet.name,description:!pet.frameCount?t('待上传动画'):prefs.enabled!==false&&shown.includes(pet.id)?t('显示中'):t('已隐藏'),selected:pet.id===activeId,action:{type:'ui-edit',petId:pet.id}});
 const activeIndex=pets.findIndex(pet=>pet.id===activeId);
 if(pets.length>1)sidebar.push(row('pet-order',[
  {id:'pet-up',type:'button',compact:true,label:t('上移'),disabled:activeIndex<=0,action:{type:'ui-reorder',petId:activeId,direction:-1}},
  {id:'pet-down',type:'button',compact:true,label:t('下移'),disabled:activeIndex>=pets.length-1,action:{type:'ui-reorder',petId:activeId,direction:1}}]));
 sidebar.push({id:'create-line',type:'separator',compact:true},
  row('create-pet',[
   {id:'newName',type:'input',compact:true,label:t('新宠物名称'),value:nameInput.value},
   {id:'create',type:'button',compact:true,label:t('创建宠物'),action:{type:'ui-create'}}],'bottom'),
  row('import-row',[{id:'import-pet',type:'file',compact:true,label:t('导入宠物包…'),accept:'.mspet',multiple:false,action:{type:'ui-import-pet'}}]));
 const detail=[],target=pets.find(pet=>pet.id===activeId);
 if(target){
  const summary=[];
  if(target.frameCount){try{
   const key=JSON.stringify([target.id,target.spriteKey,target.frameCount,target.frameWidth,target.frameHeight,target.animations?.IDLE,target.idleFrames,target.mirrored===true]);
   if(managerPreview?.key!==key){
    const loaded=await loadSheetUrl(target);
    managerPreview={key,src:await previewSprite({src:loaded.url},target)};
   }
   summary.push({id:'preview',type:'image',src:managerPreview.src,label:target.name,width:40,height:40});
  }catch(error){status=String(error)}}
  summary.push({id:'settings-column',type:'column',label:'',children:[
   {id:'name',type:'heading',compact:true,label:target.name},
   row('display-row',[
    {id:'pet-visible',type:'toggle',compact:true,label:t('宠物显示'),value:target.frameCount>0&&prefs.enabled!==false&&shown.includes(target.id),disabled:!target.frameCount,action:{type:'ui-visible',petId:target.id}},
    {id:'mirror',type:'toggle',compact:true,label:t('水平镜像'),value:target.mirrored===true,action:{type:'ui-mirror',petId:target.id}}]),
   row('scale-row',[
    {id:'scale',type:'number',compact:true,label:t('缩放倍率'),value:target.scale||2,min:1,max:4},
    {id:'save-scale',type:'button',compact:true,label:t('应用'),action:{type:'ui-scale',petId:target.id}}],'bottom')
  ]});
  detail.push(row('header',summary),
   {id:'animations-line',type:'separator',compact:true},
   row('animation-header',[
    {id:'animation-title',type:'heading',compact:true,label:t('动画槽位')},
    {id:'add-trigger',type:'button',compact:true,label:t('添加动画槽…'),action:{type:'ui-add-trigger',petId:target.id}}]));
  const animations=animationMap(target);
  for(const name of animationSlots(target)){
   const trigger=target.triggerSlots?.find(slot=>slot.id===name),condition=TRIGGER_CONDITIONS.find(item=>item[0]===trigger?.event),count=animations[name]?.length||0;
   const toolNames={pencil:'画笔',eraser:'橡皮',fill:'填充',eyedropper:'吸色',selection:'选区',move:'移动',shape:'形状',line:'线条',text:'文字',hand:'抓手',zoom:'缩放',rotate:'旋转',airbrush:'喷枪',smooth:'平滑',liquify:'液化'};
   const label=condition?t(condition[1])+(trigger.tool?' · '+t(toolNames[trigger.tool]||trigger.tool):''):(name==='SHOW'?t('出场'):name==='IDLE'?t('待机'):t('条件动画'));
   detail.push({id:'slot-'+name,type:'slot',compact:true,contextAction:trigger?{type:'ui-edit-trigger',petId:target.id,slotId:trigger.id}:undefined,
    tooltip:(condition?t(condition[2])+'\n':'')+t('每个槽位独立上传、替换或清除。支持 GIF、PNG、WebP。'),
    label,description:count?t('{count} 帧',{count}):t('未上传'),children:[
     ...(trigger?[{id:'remove-'+name,type:'button',compact:true,label:t('删除槽位'),action:{type:'ui-remove-trigger',petId:target.id,animation:name}}]:[]),
     {id:'clear-'+name,type:'button',compact:true,label:t('清除'),disabled:!count,action:{type:'ui-clear-slot',petId:target.id,animation:name}},
     {id:'upload-'+name,type:'file',compact:true,label:t('上传动画'),multiple:false,action:{type:'ui-upload-slot',petId:target.id,animation:name}}
    ]});
  }
  detail.push({id:'package-line',type:'separator',compact:true},row('package-actions',[
   {id:'export-pet',type:'button',compact:true,label:t('导出宠物包…'),action:{type:'ui-export-pet',petId:target.id}},
   ...(target.id!==BUILT_IN.id?[{id:'delete-'+target.id,type:'button',compact:true,label:t('删除此宠物'),action:{type:'ui-delete',petId:target.id}}]:[])
  ]));
 }""")
    source = once(source, "id:'trigger-dialog',type:'dialog',label:", "id:'trigger-dialog',type:'dialog',compact:true,width:285,dismissOutside:true,label:")
    source = once(source, "children:[{id:'drop-import-message',type:'message',label:status},{id:'drop-import-close',type:'button',label:t('关闭'),action:{type:'ui-dismiss-import'}}]", "children:[{id:'drop-import-message',type:'message',label:status},row('drop-import-actions',[{id:'drop-import-close',type:'button',compact:true,label:t('关闭'),action:{type:'ui-dismiss-import'}}],'end')]")
    source = once(source, "{id:'confirm-trigger',type:'button',label:editing?t('保存设置'):t('新增槽位'),primary:true,action:{type:'ui-confirm-trigger',petId:target.id}}", "row('trigger-actions',[{id:'confirm-trigger',type:'button',compact:true,label:editing?t('保存设置'):t('新增槽位'),primary:true,action:{type:'ui-confirm-trigger',petId:target.id}}],'end')")
    for node in ('trigger-event', 'trigger-tool', 'trigger-idle', 'trigger-cooldown'):
        source = once(source, f"id:'{node}',", f"id:'{node}',compact:true,")
    source = once(source, "id:'trigger-repeat-'+event,", "id:'trigger-repeat-'+event,compact:true,")

    source = once(source, "id:'manager-layout',type:'split',", "id:'manager-layout',type:'split',compact:true,")

    source = once(source, "id:'pet-list',type:'sidebar',", "id:'pet-list',type:'sidebar',compact:true,")
    source = once(source, "id:'drop-import-result',type:'dialog',compact:true,", "id:'drop-import-result',type:'dialog',compact:true,width:285,")

    source = once(source, 'let renderRevision=0;', 'let renderRevision=0,managerPreview=null;')

    # Object URLs are gone. The original finally guards remain harmless and
    # preserve sequencing; remove the unreachable browser operation explicitly.
    source = source.replace('if(loaded.revoke)URL.revokeObjectURL(loaded.url)', '/* native PNG data URL has no revocable handle */')
    for forbidden in ['document.createElement', 'new Image(', 'new ImageDecoder', 'URL.', 'crypto.subtle', 'crypto.getRandomValues', 'new TextEncoder', 'new TextDecoder', 'atob(', 'btoa(']:
        if forbidden in source:
            raise ValueError(f'Unadapted browser operation: {forbidden}')
    return source


def pet_window(source):
    # Keep the actual playback/trigger/drag state machine; replace its display
    # and event boundary with explicit native sprite operations.
    source = source[source.index('<script>')+8:source.rindex('</script>')]
    source = region(source, 'const loadSheetUrl=', 'const decodeImage=', """const loadSheetUrl=async pet=>{if(pet.source==='builtin'){const bytes=await moonsprite.resources.read('sprite');return{url:'data:image/png;base64,'+moonsprite.encoding.toBase64(new Uint8Array(bytes)),revoke:false}}const dataUrl=await spriteRead(pet.spriteKey||pet.id);if(typeof dataUrl!=='string')throw new Error(t('宠物素材已丢失：{name}',{name:pet.name}));return{url:dataUrl,revoke:false}};""")
    source = region(source, 'const decodeImage=', 'const expandedSize=', '')
    source = region(source, 'const petElement=', 'let draggingAnimation=', """let infoHidden=true,noticeHidden=true,infoText='',noticeText='',spriteHidden=false,spriteViewport={width:120,height:120};
const spriteListeners=new Map(),elementListeners=new Map();
const listen=(map,type,listener)=>{let callbacks=map.get(type);if(!callbacks)map.set(type,callbacks=[]);callbacks.push(listener)};
const onSprite=(type,listener)=>listen(spriteListeners,type,listener);
const onSpriteElement=(type,listener)=>listen(elementListeners,type,listener);
const emitSprite=(type,event)=>{if(type==='pointermove'&&!event.spriteTarget)for(const listener of elementListeners.get('pointerleave')||[])listener(event);if(event.spriteTarget||type==='pointerleave'||type==='lostpointercapture')for(const listener of elementListeners.get(type)||[])listener(event);for(const listener of spriteListeners.get(type)||[])listener(event)};
const readBounds=async()=>{const bounds=await moonsprite.window.getBounds();spriteViewport=bounds;return bounds};
const writeBounds=async bounds=>{await moonsprite.window.setBounds(bounds);spriteViewport=bounds};
const spriteRect=()=>{const width=pet.frameWidth*scaleOf(),height=pet.frameHeight*scaleOf();return{left:(spriteViewport.width-width)/2,top:spriteViewport.height-200-height,width,height}};
""")
    source = region(source, 'const hitCurrentPixel=', "petElement.addEventListener('pointermove',event=>{if(pointer?.dragged)return;", "const hitCurrentPixel=event=>!!pet&&event.opaque===true;")
    source = region(source, 'const updateHitRegion=', 'const scheduleHitRegion=', 'const updateHitRegion=()=>positionBubbles();')
    source = once(source, 'requestAnimationFrame(()=>{hitRegionDirty=false;updateHitRegion()})', "Promise.resolve().then(()=>{hitRegionDirty=false;return updateHitRegion()}).catch(error=>moonsprite.diagnostics.log(String(error),'error'))")
    source = region(source, 'const updateScale=', 'const boundsForAnimation=', "const updateScale=()=>moonsprite.sprite.present({scale:scaleOf(),mirrored:pet.mirrored===true,nativeDrag:true}).then(()=>setExpanded(desiredExpanded,true)).then(constrainPet);")
    source = once(source, "context.clearRect(0,0,pet.frameWidth,pet.frameHeight);const delay=pet.durations?.[frames[index]]||125;context.save();if(pet.mirrored){context.translate(pet.frameWidth,0);context.scale(-1,1)}context.drawImage(image,0,-frames[index]*pet.frameHeight);context.restore();", "const delay=pet.durations?.[frames[index]]||125;moonsprite.sprite.present({frame:frames[index],scale:scaleOf(),mirrored:pet.mirrored===true}).catch(error=>moonsprite.diagnostics.log(String(error),'error'));")
    source = region(source, 'const revealBubble=', 'const showInfo=', "const revealBubble=async kind=>{if(kind==='info')infoHidden=false;else noticeHidden=false;await positionBubbles()};")
    source = region(source, 'const showInfo=', 'const showNotice=', """const showInfo=async()=>{if(!project){await showNotice(t('{name}在这里陪你。打开工程后，点击可查看工程信息。',{name:pet?.name||t('宠物')}));return}if(!infoHidden){infoHidden=true;await syncBubbleLayout();return}noticeHidden=true;infoText=project.name+'\\n'+project.width+' × '+project.height+' · '+project.colorMode+'\\n'+t('图层 {layers} · 帧 {frames}',{layers:project.layerCount,frames:project.frameCount})+'\\n'+(project.dirty?t('有未保存修改'):t('已保存'));await setExpanded(true);await revealBubble('info')};""")
    source = region(source, 'const positionBubbles=', 'const contentBounds=', """const bubbleState=new Map();
const positionBubbles=async()=>{
 if(!pet)return;
 const bounds=animationBounds||spriteBounds||{x:0,y:0,width:pet.frameWidth,height:pet.frameHeight};
 const changed=[];
 for(const [kind,visible,text] of [['info',!infoHidden,infoText],['notice',!noticeHidden,noticeText]]){
  const key=visible?JSON.stringify([text,bounds]):false;
  if(bubbleState.get(kind)===key)continue;
  bubbleState.set(kind,key);
  changed.push(moonsprite.sprite.bubble({kind,visible,text,bounds}).catch(error=>{if(bubbleState.get(kind)===key)bubbleState.delete(kind);throw error}));
 }
 await Promise.all(changed);
};""")
    source = region(source, 'const findSpriteBounds=', 'const movePet=', '')
    source = region(source, 'const loadPet=', '// Embedded surfaces', """const loadPet=async next=>{clearInteraction();animationToken++;triggerLast.clear();const loaded=await loadSheetUrl(next);const decoded=await moonsprite.sprite.load({src:loaded.url,frameWidth:next.frameWidth,frameHeight:next.frameHeight,frameCount:next.frameCount});sheetUrl=loaded.url;sheetRevoke=false;image=decoded;frameBounds=decoded.frames;displayedFrame=0;spriteBounds=decoded.bounds;pet={...next,idleFrames:next.animations?(next.animations.IDLE?.length?next.animations.IDLE:next.animations.SHOW?.length?next.animations.SHOW:[0]):next.idleFrames?.length?next.idleFrames:Array.from({length:next.frameCount},(_,index)=>index)};await updateScale()};""")
    source = source.replace('petElement.addEventListener(', 'onSpriteElement(').replace('addEventListener(', 'onSprite(')
    source = source.replace('info.hidden', 'infoHidden').replace('notice.hidden', 'noticeHidden').replace('notice.textContent', 'noticeText').replace('document.hidden', 'spriteHidden')
    source = source.replace('canvas.getBoundingClientRect()', 'spriteRect()').replace('petElement.getBoundingClientRect()', 'spriteRect()')
    source = once(source, 'petElement.setPointerCapture(event.pointerId)', "if(!event.nativeDrag)moonsprite.sprite.capture(true).catch(error=>moonsprite.diagnostics.log(String(error),'error'))")
    source = once(source, 'if(petElement.hasPointerCapture(event.pointerId))petElement.releasePointerCapture(event.pointerId)', "if(!gesture.nativeDrag)moonsprite.sprite.capture(false).catch(error=>moonsprite.diagnostics.log(String(error),'error'))")
    source = once(source, 'dragged:false,content:contentBounds(),origin:Promise.all', 'dragged:false,nativeDrag:event.nativeDrag===true,content:contentBounds(),origin:event.nativeDrag?null:Promise.all')
    source = once(source, 'const movePet=(gesture,x,y)=>{', 'const movePet=(gesture,x,y)=>{if(gesture.nativeDrag)return Promise.resolve();')
    source = once(source, 'const event=pointer.lastEvent;pointer=null;finishPetInteraction', 'const event=pointer.nativeDrag?blurEvent:pointer.lastEvent;pointer=null;finishPetInteraction')
    source = once(source, "onSprite('blur',()=>", "onSprite('blur',blurEvent=>")
    source = source.replace("petElement.classList.remove('dragging');", '')
    source = source.replace('revealBubble(notice)', "revealBubble('notice')")
    # Replace calls only after defining readBounds/writeBounds so the wrappers
    # retain the real host methods instead of recursively calling themselves.
    first = source.index('let draggingAnimation=')
    source = source[:first] + source[first:].replace('moonsprite.window.getBounds()', 'readBounds()').replace('moonsprite.window.setBounds(', 'writeBounds(')
    source = once(source, "moonsprite.window.onMessage(message=>{if(!message)return;", """moonsprite.window.onMessage(message=>{if(!message)return;if(message.type==='sprite-event'){if(message.kind==='visibilitychange')spriteHidden=message.hidden===true;emitSprite(message.kind,{...message,preventDefault:()=>{}});return;}""")
    for forbidden in ['document.hidden','document.querySelector','document.createElement','canvas.','context.','petElement.','info.','notice.','window.inner','requestAnimationFrame','URL.','new Image(']:
        if forbidden in source:
            raise ValueError(f'Unadapted sprite operation: {forbidden}')
    return '<script>'+source+'</script>'


def convert(package, output):
    with zipfile.ZipFile(package) as archive:
        files = {name: archive.read(name) for name in archive.namelist()}
    files['ui/manager.html'] = manager(files['ui/manager.html'].decode('utf-8')).encode('utf-8')
    files['ui/pet.html'] = pet_window(files['ui/pet.html'].decode('utf-8')).encode('utf-8')
    runtime = once(files['runtime/index.html'].decode('utf-8'), "presentation:'overlay',x:position.x", "presentation:'overlay',component:'sprite',x:position.x")
    runtime = once(runtime, "date.toLocaleTimeString(petLocale,{hour:'2-digit',minute:'2-digit'})", "moonsprite.locale.formatTime(now,petLocale)")
    runtime = once(runtime, "component:'form',title:t('宠物管理')",
                   "component:'form',title:t('宠物管理'),width:505,height:345")
    files['runtime/index.html'] = runtime.encode('utf-8')
    manifest = json.loads(files['manifest.json'])
    manifest['settingsUi']['compact'] = True
    files['manifest.json'] = json.dumps(manifest, ensure_ascii=False, separators=(',', ':')).encode('utf-8')
    output.parent.mkdir(parents=True, exist_ok=True)
    # The normal package installer owns transactional deployment and state;
    # this deterministic asset retains the original version and sprite.
    with zipfile.ZipFile(output, 'w', compression=zipfile.ZIP_DEFLATED) as archive:
        for name, data in sorted(files.items()):
            entry = zipfile.ZipInfo(name, date_time=(1980, 1, 1, 0, 0, 0))
            entry.compress_type = zipfile.ZIP_DEFLATED
            archive.writestr(entry, data)
    print('Native pet resources converted; original version and sprite preserved.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    convert(args.source, args.output)
