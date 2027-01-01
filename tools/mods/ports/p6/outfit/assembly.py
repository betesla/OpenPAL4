"""Joint-local accessories for the seven signed flight rigs. No game assets."""
import math


def cuff():
    mesh=[]
    def triangle(a,b,c,tint):
        mesh.extend(([a,b,c,tint],[c,b,a,tint]))
    gold=[.99,.66,.16]
    jade=[.08,.81,.68]
    def ring(i,height,r):
        a=i*math.pi/6
        return [r*math.cos(a),height,r*math.sin(a)]
    for i in range(12):
        for lo,hi,r,tint in ((-2,-1,5.5,gold),(-1,1,5,jade),(1,2,5.5,gold)):
            a,b,c,d=ring(i,lo,r),ring(i+1,lo,r),ring(i+1,hi,r),ring(i,hi,r)
            triangle(a,b,c,tint)
            triangle(a,c,d,tint)
        if i%3==0:
            triangle(ring(i-1,0,5),ring(i+1,0,5),ring(i,5,9),gold)
    return mesh


def streamer():
    mesh=[]
    for sign in (-1,1):
        a,b,c,d=[0,0,0],[5*sign,-8,-15],[0,-7,-17],[9*sign,-11,-33]
        for p,q,r,color in ((a,b,c,[.98,.24,.12]),(b,c,d,[1,.59,.14])):
            mesh.extend(([p,q,r,color],[r,q,p,color]))
    return mesh


def tracks(rigs):
    """Separate owners, exact skeleton and wrist binding, independently removable."""
    tracks={"cuff":{},"streamer":{},"gesture":{}}
    for model,rig in rigs.items():
        wrist=rig[5][1][2]
        def make(order,keys,**extra):
            return dict(schema=1,order=order,role=0,model=model,frames=rig[0],frame=wrist,
                        seconds=2.4,keys=keys,**extra)
        tracks["cuff"]["outfit/slot/cuff_"+model]=make(1,[[0,[0,0,0]],[1,[0,0,0]]],mesh=cuff())
        tracks["streamer"]["outfit/slot/streamer_"+model]=make(2,
            [[0,[0,0,0]],[.5,[1,2,0]],[1,[0,0,0]]],mesh=streamer())
        tracks["gesture"]["pose/layer/gesture_"+model]=make(3,
            [[0,[-13,0,0]],[.5,[17,32,0]],[1,[-13,0,0]]])
    return tracks
