// A table is local to this signed scene, not a global guest variable.
function direct(input:any):any {
    const s=input.state;
    const {send,show,button,complete}=batch(s);
    const k=input.event==='choice'?input.button:-1;
    const guest=()=>venue.guests[s.guest];
    const seat=()=>venue.seats[s.seat];
    const side=()=>seat()[2]>venue.stage[2]?1:-1;
    const selected=()=>s.picks.map((i:number)=>cast[s.line[i]]);
    const quote=()=>selected().reduce((p:number,r:any)=>p+r.price,0);
    const title=()=>selected().map((r:any)=>r.name).join(' ')+' 共'+quote()+'金';
    const away=()=>guest() && (s.mode==='choose'||s.mode==='held'||s.mode==='show') &&
        (s.mode==='show'?selected():s.line.map((n:number)=>cast[n])).some((r:any)=>r.id===guest().id);
    function reset(){
        Object.assign(s,{mode:'lobby',seat:-1,guest:-1,pledged:false,full:true,eyes:true,
            paid:0,tips:0,line:[],bag:[],picks:[],closing:false,busy:false,guestSeat:-1,retiring:[],ready:0});
    }
    function nearest(){
        const [x,y,z]=input.position;
        let limit=venue.near,found=-1;
        venue.seats.forEach(([a,b,c]:number[],i:number)=>{
            const dist=Math.hypot(x-a,z-c);
            if(dist<limit && Math.abs(y-b)<85){found=i;limit=dist;}
        });
        return found;
    }
    function atEntrance(){
        // The public table itself is also a discoverable landmark. Movement
        // remains stock until the player explicitly chooses the action.
        return input.nearNpc || nearest()>=0;
    }
    function bindCast(){
        for(let i=0;i<s.line.length;i++)send('hit.bind',{id:i,role:'slot'+i,offset:[0,30,0],radius:26});
    }
    function retireLine(keep:boolean){
        s.retiring=s.line.map((n:number,k:number)=>({model:cast[n].id,p:mark(k,s.picks.includes(k)?32:0),k}))
            .filter((r:any)=>!keep || !s.picks.includes(r.k));
    }
    function retireShow(){
        const n=s.picks.length;
        s.retiring=selected().map((r:any,i:number)=>({model:r.id,p:danceMark(i,n)}));
    }
    function draw(){
        let seed=input.seed>>>0;
        const rand=()=>seed=(Math.imul(seed,1664525)+1013904223)>>>0;
        const held=new Set(selected().map((p:any)=>p.family));
        for(let i=0;i<6;i++)if(!s.picks.includes(i)){
            for(;;){
                if(!s.bag.length){
                    const families=new Map();
                    cast.forEach((r:any,id:number)=>{
                        if(!families.has(r.family)||(rand()&1))families.set(r.family,id);
                    });
                    s.bag=Array.from(families.values());
                    for(let n=s.bag.length-1;n>0;n--){
                        const k=rand()%(n+1);[s.bag[n],s.bag[k]]=[s.bag[k],s.bag[n]];
                    }
                }
                let id=s.bag.pop(),name=cast[id].family;
                if(held.has(name))continue;
                if(guest() && name===guest().name){
                    if(!s.pledged)continue;
                    id=cast.findIndex((r:any)=>r.id===guest().id);
                }
                s.line[i]=id;held.add(name);break;
            }
        }
    }
    function camera(){
        send('camera.reset');
        send('input.claim',{pan:s.eyes});
        const [x,y,z]=seat();
        if(s.eyes)send('camera.look',{eye:{role:'viewer',offset:[0,47,-side()*22]},target:[staging.offsets[s.seat],1,venue.stage[2]]});
    }
    function mark(i:number,step=0){
        return [staging.offsets[s.seat]+side()*(i-2.5)*36,venue.stage[1],venue.stage[2]+side()*step,side()>0?0:180];
    }
    function danceMark(i:number,count:number){
        const sign=side(),c=i-(count-1)*.5;
        return [staging.offsets[s.seat]+sign*c*venue.gap,venue.stage[1],
                venue.stage[2]+sign*((count-1)*4-Math.abs(c)*17),sign>0?0:180];
    }
    function build(){
        s.ready=0;
        const performing=s.mode==='show',sign=side(),dx=staging.offsets[s.seat];
        const actors:any[]=[role('viewer',venue.host,seat(),'c16')];
        const [x,y,z,az]=seat();
        if(guest() && !away()){
            const [u,v,w]=venue.seats[s.guestSeat];
            actors.push(role('companion',guest().id,[u,v,w,Math.atan2(x-u,z-w-19*sign)*180/Math.PI],'c16'));
        }
        actors.push(role('server',venue.server,[x,y-10000,z,az],'c20'));
        staging.props.forEach((p:any,i:number)=>actors.push({id:'item'+i,model:p.model.slice(6),path:[[0,x,y-10000,z,0]]}));
        if(performing){
            const count=s.picks.length;
            selected().forEach((r:any,i:number)=>{
                actors.push(role('solo'+i,r.id,danceMark(i,count),venue.songs[s.song].clip));
            });
        }else if(s.mode==='choose'){
            let rank=0;
            for(let j=0;j<s.line.length;j++){
                const i=sign>0?j:s.line.length-1-j;
                const kept=s.picks.includes(i);
                const p=mark(i,kept?32:0),a=role('slot'+i,cast[s.line[i]].id,p,'idle',true);
                if(!kept){
                    const [landing,level,foot]=staging.lane;
                    const start=rank++*staging.interval,end=start+(landing-p[0])/staging.speed;
                    s.ready=Math.max(s.ready,Math.ceil((end+.53)*1000));
                    a.path=[[0,landing,level-10000,p[2],270]];
                    if(start>0)a.path.push([start,landing,level-10000,p[2],270]);
                    a.path.push([start+.001,landing,level,p[2],270],
                        [start+(landing-foot)/staging.speed,foot,p[1],p[2],270],
                        [end,p[0],p[1],p[2],270],[end+.14,p[0],p[1],p[2],270],
                        [end+.53,p[0],p[1],p[2],sign>0?360:180]);
                    a.clips=[{at:0,clip:'walk',loop:true},{at:end,clip:'idle',loop:true}];
                }
                actors.push(a);
            }
        }
        // Rebuild both lanes on one clock. Departures use the far edge
        // of the stairs; no role from the previous stage survives by handle.
        const [landing,level,foot]=staging.lane;
        s.retiring.sort((a:any,b:any)=>b.p[0]-a.p[0]).forEach((out:any,i:number)=>{
            const [x,y,z,yaw]=out.p;
            const back=venue.stage[2]-sign*26;
            const turn=.35+i*.5,pass=turn+Math.max(.2,(foot-x)/staging.speed);
            const top=pass+(landing-foot)/staging.speed,exit=top+.55;
            const a=role('out'+i,out.model,out.p,'idle',true);
            a.path=[[0,x,y,z,yaw],[turn,x,y,back,90],[pass,foot,y,back,90],
                    [top,landing,level,back,90],[exit,landing+25,level,back,90],[exit+.001,landing+25,level-10000,back,90]];
            a.clips.push({at:turn,clip:'walk',loop:true});
            actors.push(a);
        });
        s.retiring=[];
        const plan=performing?{track:'t'+s.song,reverse:sign<0,shift:dx,pivot:venue.stage[2],distance:1+.19*(s.picks.length-1)}:
            {duration:3600,camera:[[0,dx,26,venue.stage[2]+sign*248,dx,0,venue.stage[2]]]};
        send('scene.spawn',{actors,absolute:true,...plan});
        const hide=(input.actors||[]).filter((a:any)=>a.kind==='npc' && a.role===venue.npc).map((a:any)=>a.handle);
        send('scene.patch',{hide});
        if(s.mode==='choose'){
            bindCast();
            send('timeline.at',{ms:s.ready,id:'ready'});
        }
        s.busy=false;s.paused=false;camera();
    }
    function gesture(mode:string){
        const [x,y,z,az]=seat(),sign=side();
        const play=(role:string,clip:string,ms=3200)=>send('actor.play',{role,clip,ms});
        const attach=(id:number,carrier:string)=>{
            const p=staging.props[id];
            send('actor.attach',{role:'item'+id,carrier,tilt:p.tilt,bone:p.wrist,ms:2970});
        };
        if(mode==='drink'||mode==='both'){
            if(!s.full){show('杯里空了，先斟一杯吧。');return;}
            s.full=false;play('viewer','c19');attach(0,'viewer');
            if(mode==='both')play('companion','c17',2000);
            show('请。');
        }else if(mode==='pour'){
            s.full=true;
            const at=[x+sign*5,y-6.39,z-sign*28];
            send('actor.move',{role:'server',from:at,to:at,yaw:az+180,ms:3200});
            play('server','c20');attach(1,'server');
            send('fx.emit',{kind:'line',from:{role:'item1',offset:[0,1,0]},to:[x,y+15,z-sign*30],
                ms:1050,delay:955,size:1.7,color:0xffe9afcb});
            show('酒已斟满');
        }else if(mode==='tip'){
            play('viewer','c21');
            send('fx.emit',{kind:'burst',from:{role:'viewer',bone:staging.props[0].wrist},
                count:16,delay:840,ms:1270,size:5,color:0xffc845ff});
        }
        else{
            play('companion','c18');show(guest().name+' · '+guest().lines[mode==='talk'?0:1]);
        }
        if(s.eyes && (mode==='drink'||mode==='both'))
            send('camera.look',{eye:{role:'viewer',offset:[0,49,-sign*7]},target:{role:'item0',offset:[0,0,-sign*14]},delay:150,ms:2600});
        else send('camera.look',{eye:[x+sign*68,y+59,z-sign*124],target:[x,y+23,z-sign*12],ms:3200});
        s.busy=true;send('timeline.at',{ms:input.ms+3200,id:'idle'});
    }
    if(input.event==='enter')reset();
    if(input.event==='timer'){
        if(input.timer==='idle')s.busy=false;
        if(input.timer==='ready')s.ready=0;
    }
    if(input.event==='end'){
        if(s.mode==='held')send('wallet.cancel');
        if(s.mode==='show')retireShow();
        s.mode='table';s.picks=[];s.closing=false;build();show('曲终 · 请再点一曲');
    }
    if(k===15){
        if(s.mode==='held')send('wallet.cancel');
        send('scene.close');reset();
    }else if(s.mode==='lobby'){
        if(k===0 && atEntrance()){s.mode='room';show(venue.intro+' 请走近中央两桌。');}
        else if(k===0)show('请靠近月桂或中央两桌，再选入座。');
    }else if(s.mode==='room'){
        const n=nearest();
        if(k===1 && n>=0 && (s.guestSeat===-1 || s.guestSeat===n)){
            s.guest=s.guest+1===venue.guests.length?-1:s.guest+1;s.pledged=false;
            s.guestSeat=guest()?n:-1;
            show(guest()?guest().name+' · 同席，点名字换人':'送客');
        }
        if(k===0){
            s.seat=nearest();
            if(s.seat<0)show('请走到中央楼梯正对的两桌席边。');
            else if(guest() && s.guestSeat!==(s.seat^1))show('同席已占'+(s.guestSeat+1)+'号位，请坐'+((s.guestSeat^1)+1)+'号位。');
            else{s.mode='table';build();show('请选择曲目 · 随机抽取六人');}
        }
    }else if(s.mode==='held'){
        if(k===0){retireLine(true);s.mode='show';s.paid+=quote();build();send('wallet.commit');show('开舞 · 已付'+quote()+'金');}
        if(k===1){send('wallet.cancel');s.mode='choose';bindCast();}
        if(k===2)show(title());
    }else if(k===14){s.eyes=!s.eyes;camera();}
    else if(k>=9){
        if(s.paused)show('请先继续演出');
        else if(!s.busy){
            if(k===12){s.pledged=!s.pledged;show(s.pledged?'说好了，若抽到我，就上台为你舞一曲。':'那就不去抽签了，陪你看舞。');}
            else gesture(k===9?'talk':k===10?'review':k===11?'both':s.full?'drink':'pour');
        }
    }else if(s.mode==='show'){
        if(k===0){s.paused=!s.paused;send('audio.pause',{paused:s.paused});}
        if(k===1&&!s.busy&&!s.paused){
            if(input.balance<venue.tip)show('余钱不足');
            else{
                send('wallet.reserve',{id:'tip',amount:venue.tip});send('wallet.commit');
                s.tips+=venue.tip;gesture('tip');show('已赏'+s.tips+'金');
            }
        }
        if(k===2){
            if(s.closing){retireShow();s.mode='table';s.picks=[];s.closing=false;build();}
            else s.closing=true;
        }
        if(k===4)s.closing=false;
        if(k===3)show('曲费'+s.paid+' · 赏'+s.tips+' · 余'+input.balance+'金');
    }else if(k===8){
        if(s.mode==='table'){s.mode='room';send('scene.close');}
        else{retireLine(false);s.mode='table';s.picks=[];build();}
    }else if(s.mode==='table'&&k>=0){
        s.song=k;s.mode='choose';draw();build();show('点名字选一至五人 · 换批保留已选');
    }else if(s.mode==='choose'&&k>=0){
        if(input.ms<s.ready)show('请稍候，舞者正在入场。');
        else if(k===6){retireLine(true);draw();build();}
        else if(k===7){
            if(!s.picks.length)show('请先点选舞者');
            else if(quote()>input.balance)show(title()+' · 余钱不足');
            else{s.mode='held';send('hit.clear');send('wallet.reserve',{amount:quote(),id:'song'+s.song});show(title()+' · 确认付款？');}
        }else{
            const was=s.picks.includes(k);
            if(!was && s.picks.length>=5)show('最多五人');
            else{
                if(was)s.picks.splice(s.picks.indexOf(k),1);else s.picks.push(k);
                const from=mark(k,was?32:0),to=mark(k,was?0:32);
                send('scene.patch',{actors:[{role:'slot'+k,path:[[0,...from],[.64,...to]],
                    clips:[{at:0,clip:'walk',loop:true,speed:was?-1:1},{at:.64,clip:'idle',loop:true}]}]});
                show(cast[s.line[k]].name+' '+cast[s.line[k]].price+'金 · 共'+quote()+'金');
            }
        }
    }
    if(s.mode==='lobby')button(0,input.nearNpc?'月桂·入座':atEntrance()?'花间宴':'寻找月桂');
    else{
        button(15,'离席');
        if(s.mode==='room'){
            const n=nearest();button(0,n<0?'找席位':'入座'+(n+1));if(n>=0 && (s.guestSeat===-1 || s.guestSeat===n))button(1,guest()?guest().name:'邀客');
        }else if(s.mode==='held'){button(0,'付款');button(1,'撤回');button(2,'核对');}
        else{
            if(s.mode==='show'){
                button(0,s.paused?'继续':'暂停');button(1,'撒钱');button(2,s.closing?'确认停':'停曲');button(3,'账单');
                if(s.closing)button(4,'取消停');
            }else if(s.mode==='choose'){
                s.line.forEach((n:number,i:number)=>button(i,(s.picks.includes(i)?'+':'')+cast[n].name));
                button(6,'换批');button(7,'核价');button(8,'选曲');
            }else{venue.songs.forEach((t:any,i:number)=>button(i,t.name));button(8,'起身');}
            if(guest()&&!away()){
                button(9,'闲聊');button(10,'评曲');button(11,'对饮');if(s.mode==='table')button(12,s.pledged?'留席':'邀舞');
            }
            button(13,s.full?'饮酒':'斟酒');button(14,s.eyes?'舞台':'席间');
        }
    }
    return complete();
}
