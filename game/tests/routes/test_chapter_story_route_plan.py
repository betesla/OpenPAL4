"""Generate provisional ordinary-input paths from exported original floor meshes."""
import argparse
import maze_floor_route as maze
import json
import math
from pathlib import Path

CASES = [
    ("m01_tomb", "m01-1", (504.0479,42.7397,351.6856), (-549.638,-124.156,-1134.272), (-593.947,-1157.439)),
    ("m01_exit", "m01-3", (130,-128,-948), (-658.277,41.317,2658.819), (-615.875,2685.315)),
    ("q01_house", "q01", (-2308,-119,-1302), (-572.333,62.293,-603.838), (-576.149,-584.205)),
    ("q01_tree_n02", "n02", (-139,6,52), (-151.279,6.086,103.469), (-168.599,93.469)),
    ("q01_tree_q01", "q01", (-590.3,56.1,-442.8), (905.640,958.825,-1121.696), (901.281,-1071.886)),
]

def compact(triangles, chain, points):
    corridor = [triangles[index] for index in chain]
    def covered(a, b):
        count = max(1, math.ceil(math.dist(a,b) / 2))
        return all(any(maze._height_at(a[0]+(b[0]-a[0])*i/count,
                                       a[1]+(b[1]-a[1])*i/count, t) is not None
                       for t in corridor) for i in range(count+1))
    result=[]; current=0
    while current < len(points)-1:
        end = len(points)-1
        while end > current+1 and not covered(points[current],points[end]): end -= 1
        if not covered(points[current],points[end]): raise ValueError("floor corridor segment not covered")
        result.append(points[end]); current=end
    return result

def main():
    parser=argparse.ArgumentParser(); parser.add_argument("geometry_dir",type=Path); parser.add_argument("output_dir",type=Path)
    args=parser.parse_args(); args.output_dir.mkdir(parents=True,exist_ok=True)
    report=[]
    for name, scene, start, target, after in CASES:
        try:
            triangles=maze.load_floor(args.geometry_dir/scene/"geometry.json")
            route=maze.plan(triangles,start,target)
            if abs(route.start_floor_y-start[1])>10 or abs(route.target_floor_y-target[1])>10:
                raise ValueError("floor height differs by over 10 units")
            try:
                points=compact(triangles,route.triangle_indices,[(start[0],start[2]),*route.waypoints])
            except ValueError:
                # Center-to-center segments may cross outside a narrow or
                # vertically projected triangle. Try actual shared portals.
                portals=[]
                for a,b in zip(route.triangle_indices,route.triangle_indices[1:]):
                    edge=set(triangles[a]) & set(triangles[b])
                    if len(edge)!=2: raise ValueError("invalid floor portal")
                    vertices=list(edge)
                    portals.append(((vertices[0][0]+vertices[1][0])/2,(vertices[0][2]+vertices[1][2])/2))
                points=compact(triangles,route.triangle_indices,[(start[0],start[2]),*portals,(target[0],target[2])])
            points.append(after)
            if len(points)>64: raise ValueError(f"{len(points)} points exceeds 64")
            path=args.output_dir/(name+".txt")
            path.write_text("# Provisional floor route; ordinary input validation required.\n"+"".join(f"{x:.3f} {z:.3f}\n" for x,z in points),encoding="ascii")
            report.append(dict(name=name,status="candidate",start=start,target=target,after=after,triangles=len(route.triangle_indices),waypoints=len(points),start_floor_y=route.start_floor_y,target_floor_y=route.target_floor_y))
        except ValueError as e:
            report.append(dict(name=name,status="unavailable",reason=str(e)))
    (args.output_dir/"report.json").write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
    print(json.dumps(report,indent=2))

if __name__=="__main__": main()
