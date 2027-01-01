// Minimal no-libc reader for host canonical (no whitespace) JSON. Fields
// are located by key inside their own object; don't grep text from names.
static char work[131072];
int init(void){return 0;}
int initiative(int speed){return 100;}
int choose(int context){return -999;}
int impact(int amount){return 1000000;}
int settle(int outcome){return outcome;}
int pal4_json_buffer(int n){return n>0 && n<=131072?(int)work:0;}

int through(const char* s,int n,int at){
    int depth=0,quoted=0;
    for(int i=at;i<n;i++){
        char c=s[i];
        if(quoted){
            if(c=='\\')++i;else if(c=='"')quoted=0;
        }else if(c=='"')quoted=1;
        else if(c=='{' || c=='[')++depth;
        else if(c==']' || c=='}'){if(!depth)return i;--depth;}
        else if(!depth && (c==',' || c==':'))return i;
    }
    return n;
}
int locate(const char* s,int n,int pos,const char* key,int index){
    if(pos<0 || pos>=n || s[pos]!=(key?'{':'['))return -1;
    int i=pos+1;
    while(i<n && s[i]!='}' && s[i]!=']'){
        if(key){
            int end=through(s,n,i),j=0;
            if(end>=n || s[end]!=':')return -1;
            while(i+1+j<end && key[j] && key[j]==s[i+1+j])j++;
            if(!key[j] && i+2+j==end)return end+1;
            i=end+1;
        }else if(index--==0)return i;
        i=through(s,n,i);
        if(i>=n || s[i]!=',')break;
        i++;
    }
    return -1;
}
int integer(const char* s,int n,int at){
    if(at<0 || at>=n || s[at]<'0' || s[at]>'9')return -1;
    unsigned value=0;
    while(at<n && s[at]>='0' && s[at]<='9')value=value*10+s[at++]-'0';
    return (int)value;
}
int decimal(char* out,int v){
    int n=v>=10?decimal(out,v/10):0;
    out[n]='0'+v%10;
    return n+1;
}
int decide(const char* s,int n,char* out,int cap){
    if(n<1 || cap<128)return -1;
#define FIELD(o,k) locate(s,n,o,k,0)
#define AT(a,i) locate(s,n,a,0,i)
#define NUM(o,k) integer(s,n,FIELD(o,k))
    int turn=NUM(0,"turn"),actor=NUM(0,"actor"),units=FIELD(0,"units");
    int targets=FIELD(0,"attack"),target=integer(s,n,AT(targets,0));
    if(actor<0 || actor>127 || target<0 || target>127 || turn<1 || turn>4096)return -1;
    int self=AT(units,actor),other=AT(units,target);
    int side=FIELD(self,"enemy"),opposite=FIELD(other,"enemy");
    if(side<0 || side>=n || opposite<0 || opposite>=n || s[side]==s[opposite] ||
       NUM(self,"hp")<=0 || NUM(other,"hp")<=0)return -1;
    int mark=AT(FIELD(other,"effects"),0);
    const char* command;
    if(s[side]=='t'){command="guard\"";target=actor;}
    else if(turn<=2){
        if(turn==2 && NUM(mark,"stacks")!=1)return -1;
        command="skill\",\"skill\":\"sigil\"";
    }else if(mark>=0){
        if(NUM(mark,"stacks")!=2)return -1;
        if(NUM(mark,"remaining")==3){command="guard\"";target=actor;}
        else command="skill\",\"skill\":\"erase\"";
    }else{
        command="attack\"";
        int low=NUM(other,"hp");
        for(int i=1;i<128;i++){
            int choice=integer(s,n,AT(targets,i));
            if(choice<0)break;
            int hp=NUM(AT(units,choice),"hp");
            if(hp>0 && hp<low){low=hp;target=choice;}
        }
    }
    int p=0;
#define APPEND(text) do{const char* b=(text);while(*b)out[p++]=*b++;}while(0)
    APPEND("{\"turn\":");p+=decimal(out+p,turn);
    APPEND(",\"actor\":");p+=decimal(out+p,actor);
    APPEND(",\"target\":");p+=decimal(out+p,target);
    APPEND(",\"command\":\"");APPEND(command);out[p++]='}';
    return p;
}
