// Stateless reducer toolkit. Commands and state cross the signed provider ABI
// together. Host commits the candidate only when the transition succeeds.
function init():number{return 0;}
function press(n:number):number{return n>=0&&n<32?n:-1;}
function batch(s:any){
    const commands:any[]=[];
    const buttons:any[]=[];
    const send=(op:string,fields:any={})=>commands.push({op,...fields});
    const show=(text:string)=>send('ui.notice',{text});
    const button=(id:number,text:string,slot:number=id)=>buttons.push({id,text,slot});
    const complete=()=>{send('ui.present',{buttons});return {state:s,commands};};
    return {send,show,button,complete};
}
function role(id:string,model:string,p:number[],clip:string,loop=false){
    return {id,model,path:[[0,...p]],clips:[{at:0,clip,loop}]};
}
