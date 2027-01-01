// Deliberately different rules: no tables, fees, lottery or guest slots.
// A circular cast of four. Rotate the head to swap one member of the trio.
function direct(input:any):any{
    const s=input.state;
    const {button,send,complete,show}=batch(s);
    if(input.event==='enter'){s.first=0;s.mode='lobby';s.focus=false;}
    const k=input.event==='choice'?input.button:-1;
    if(k===101 || k===104){send('scene.close');s.mode='lobby';}
    if(k===103)s.first=(s.first+1)%4;
    if(k===100 || k===102 || k===103 || input.event==='end'){
        s.mode=k===102?'show':'preview';
        const actors=[0,1,2].map(i=>role('solo'+i,cast[(s.first+i)%4].id,
            [(i-1)*48,-38.88,-89-(i===1?0:16),0],s.mode==='show'?'dance2':'idle',s.mode!=='show'));
        const stage=s.mode==='show'?{track:'t2',pivot:-89,distance:1.36}:
            {camera:[[0,0,35,148,0,0,-89]],duration:300};
        send('scene.spawn',{actors,absolute:true,...stage});
        s.focus=false;
        if(s.mode==='preview')send('hit.bind',{role:'solo1',id:3,offset:[0,31,0],radius:30});
        else send('fx.emit',{kind:'burst',from:{role:'solo1',offset:[0,37,0]},delay:500,count:24,size:4,ms:1500,color:0x72d7f8ff});
        show(actors.map((r:any,i:number)=>cast[(s.first+i)%4].name).join(' · '));
    }
    if(k===105 && s.mode==='preview'){
        s.focus=!s.focus;
        if(s.focus){
            send('scene.patch',{actors:[{role:'solo1',path:[[0,0,-38.88,-89,0],[.8,0,-38.88,-51,0]]}]});
            send('camera.look',{eye:[0,28,122],target:{role:'solo1',offset:[0,34,0]}});
        }else send('scene.patch',{reset:true});
        send('hit.bind',{role:'solo1',id:3,offset:[0,31,0],radius:30});
    }
    if(s.mode==='lobby')button(100,'三人秀',0);
    else if(s.mode==='preview'){
        button(102,'开场',1);button(103,'轮换',0);button(101,'退场',2);button(105,s.focus?'归位':'特写',3);
    }else button(104,'结束',0);
    return complete();
}
