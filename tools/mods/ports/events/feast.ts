function init():number{return 0;}
// Numbers in the public protocol follow cast.csv (one-based), not RW array offsets.
function feast(a:any):any {
    const s=host.services({op:"service.state.get"}).result;
    const actor=(id:number)=>cast[id-1];
    const family=(id:number)=>actor(id).family;
    const sum=()=>s.chosen.reduce((n:number,id:number)=>n+actor(id).price,0);
    const send=(data:any)=>{host.services({op:"service.state.set",value:s});return data;};
    if(a.op==="roster")return cast;
    if(a.op==="leave"){
        s.playing=false;s.chosen=[];s.bag=[];s.line=[];s.tips=0;
        return send({left:true});
    }
    if(a.op==="tip" && s.playing && a.gold!==undefined){
        if(a.gold<10)return {insufficient:true};
        s.tips+=10;
        return send({debit:10,tips:s.tips});
    }
    if(s.playing)throw Error("Already playing");
    if(a.op==="draw" && a.seed!==undefined && s.chosen.length<5){
        // Supply deterministic entropy instead of depending on RW's thread RNG.
        let x=a.seed>>>0;
        const random=()=>{x=(Math.imul(x,1664525)+1013904223)>>>0;return x;};
        const old=s.line.map(family);
        s.line=s.line.map((id:number)=>s.chosen.includes(id)?id:0);
        while(s.line.length<6)s.line.push(0);
        for(let slot=0;slot<6;slot++){
            if(s.line[slot])continue;
            for(;;){
                if(!s.bag.length){
                    const keys:string[]=[];
                    for(let i=1;i<=cast.length;i++){
                        const pos=keys.indexOf(family(i));
                        if(pos<0){keys.push(family(i));s.bag.push(i);}
                        else if(random()%2)s.bag[pos]=i;
                    }
                    for(let i=s.bag.length-1;i>0;i--){
                        const j=random()%(i+1);
                        [s.bag[i],s.bag[j]]=[s.bag[j],s.bag[i]];
                    }
                }
                const id=s.bag.pop();
                if(!old.includes(family(id))&&!s.line.some((k:number)=>k&&family(k)===family(id))){s.line[slot]=id;break;}
            }
        }
    }else if(a.op==="toggle" && s.line.includes(a.id)){
        const i=s.chosen.indexOf(a.id);
        if(i>=0)s.chosen.splice(i,1);
        else if(s.chosen.length<5)s.chosen.push(a.id);
        else throw Error("Five performers maximum");
    }else if(a.op==="play" && a.song<5 && s.chosen.length && a.gold!==undefined){
        if(sum()>a.gold)return {insufficient:true,cost:sum()};
        s.playing=true;
        const n=s.chosen.length;
        return send({debit:sum(),song:a.song,formation:s.chosen.map((id:number,i:number)=>{
            const x=i-(n-1)/2;
            return {id,x:39*x,y:-38.88,z:(n-1)*4-Math.abs(x)*17};
        })});
    }else throw Error("Bad feast command");
    return send({line:s.line,chosen:s.chosen,cost:sum()});
}
