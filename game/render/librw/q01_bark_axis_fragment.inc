R"(
#if !defined(GL2) && (!defined(GL_ES) || __VERSION__ >= 300)
uniform bool p4_q01_bark_axis;
uniform bool p4_q01_bark_height;

struct Q01BarkSegment {
    vec3 start,end;
    vec2 radii;
    float lengthToStart;
    float repeats;
    int limb;
};

// World-space profile fitted to Q01_clip's trunk atomic 3520 and its
// attached wood branches (not to the leaf cards or other shui1_2 trees).
// Lengths are cumulative within each limb; every U repeat count is integer.
const Q01BarkSegment q01BarkSegments[21]=Q01BarkSegment[21](
    Q01BarkSegment(vec3(-804.35,54.90,-348.08),vec3(-804.15,75.00,-337.50),vec2(33.00,29.00),0.00,3.00,0),
    Q01BarkSegment(vec3(-804.15,75.00,-337.50),vec3(-807.02,93.00,-333.40),vec2(29.00,24.96),22.72,3.00,0),
    Q01BarkSegment(vec3(-807.02,93.00,-333.40),vec3(-807.86,126.00,-328.81),vec2(24.96,22.14),41.40,3.00,0),
    Q01BarkSegment(vec3(-807.86,126.00,-328.81),vec3(-805.95,163.00,-333.99),vec2(22.14,19.96),74.73,3.00,0),
    Q01BarkSegment(vec3(-805.95,163.00,-333.99),vec3(-803.29,180.00,-332.55),vec2(19.96,17.94),112.14,3.00,0),
    Q01BarkSegment(vec3(-803.29,180.00,-332.55),vec3(-799.29,196.00,-334.12),vec2(17.94,16.39),129.40,3.00,0),
    Q01BarkSegment(vec3(-799.29,196.00,-334.12),vec3(-797.36,221.00,-304.29),vec2(16.39,12.00),145.97,2.00,1),
    Q01BarkSegment(vec3(-797.36,221.00,-304.29),vec3(-798.09,248.17,-260.82),vec2(12.00,6.44),184.94,2.00,1),
    Q01BarkSegment(vec3(-796.27,248.39,-260.88),vec3(-771.96,278.01,-247.82),vec2(5.98,3.77),236.21,1.00,2),
    Q01BarkSegment(vec3(-799.91,247.94,-260.76),vec3(-809.03,265.12,-221.86),vec2(6.91,4.00),236.21,1.00,3),
    Q01BarkSegment(vec3(-809.03,265.12,-221.86),vec3(-818.04,266.72,-196.68),vec2(4.00,4.00),279.70,1.00,3),
    Q01BarkSegment(vec3(-799.29,196.00,-334.12),vec3(-806.64,221.00,-368.96),vec2(16.39,12.60),145.97,2.00,4),
    Q01BarkSegment(vec3(-806.64,221.00,-368.96),vec3(-814.04,229.50,-388.25),vec2(12.60,4.45),189.48,2.00,4),
    Q01BarkSegment(vec3(-813.52,228.69,-387.99),vec3(-817.24,245.36,-414.59),vec2(4.43,2.63),211.82,1.00,5),
    Q01BarkSegment(vec3(-817.24,245.36,-414.59),vec3(-816.82,256.87,-440.20),vec2(2.63,1.72),243.43,1.00,5),
    Q01BarkSegment(vec3(-814.57,230.31,-388.52),vec3(-840.01,240.82,-400.73),vec2(4.47,3.76),211.82,1.00,6),
    Q01BarkSegment(vec3(-840.01,240.82,-400.73),vec3(-862.41,251.26,-423.27),vec2(3.76,2.71),241.93,1.00,6),
    Q01BarkSegment(vec3(-788.20,208.44,-338.74),vec3(-764.18,215.09,-340.93),vec2(6.71,2.94),145.97,1.00,7),
    Q01BarkSegment(vec3(-764.18,215.09,-340.93),vec3(-755.86,221.00,-340.41),vec2(2.94,3.00),170.99,1.00,7),
    Q01BarkSegment(vec3(-755.86,221.00,-340.41),vec3(-742.23,230.53,-339.44),vec2(3.00,1.81),181.21,1.00,7),
    Q01BarkSegment(vec3(-762.64,137.12,-339.27),vec3(-732.98,142.72,-331.71),vec2(2.79,1.28),116.00,1.00,8)
);

struct Q01BarkUv {
    vec2 uv,dx,dy;
    vec3 around,along;
    vec3 uGradient,vGradient;
};

struct Q01BarkProjection {
    Q01BarkUv primary,secondary;
    float weight,secondaryWeight;
};

float q01BarkScore(Q01BarkSegment segment,vec3 position,vec3 normal){
    vec3 span=segment.end-segment.start;
    float lengthOfSpan=length(span);
    vec3 axis=span/lengthOfSpan;
    vec3 offset=position-segment.start;
    float along=dot(offset,axis);
    float nearest=clamp(along,0.0,lengthOfSpan);
    float radius=mix(segment.radii.x,segment.radii.y,nearest/lengthOfSpan);
    float radial=length(offset-axis*along);
    float tubeFit=abs(radial-radius)/max(0.66*radius,3.0);
    float outside=abs(along-nearest)/max(0.42*lengthOfSpan,radius);
    return 0.76*tubeFit+1.22*outside+0.47*abs(dot(normal,axis));
}

Q01BarkUv q01BarkCoordinates(Q01BarkSegment segment,vec3 position,vec3 worldDx,vec3 worldDy){
    vec3 axis=normalize(segment.end-segment.start);
    // Limbs share a fixed seam reference with their neighboring spans. The
    // projected reference stays perpendicular while the axis changes.
    vec3 reference=segment.limb==0?vec3(0.0,0.0,1.0):vec3(0.0,1.0,0.0);
    vec3 t=normalize(reference-axis*dot(axis,reference));
    vec3 b=cross(axis,t);
    vec3 offset=position-segment.start;
    vec2 radius=vec2(dot(offset,t),dot(offset,b));
    float radial2=max(dot(radius,radius),0.01);
    vec3 around=-radius.y*t+radius.x*b;
    // Derivative of atan2, rather than a difference of wrapped azimuths, so
    // crossing the cylinder seam doesn't pick a much coarser mip.
    vec3 uGradient=around*(segment.repeats/(6.28318530718*radial2));
    vec3 vGradient=axis/44.0;
    float azimuth=dot(radius,radius)>1.0e-5?atan(radius.y,radius.x):0.0;
    vec2 uv=vec2(azimuth*segment.repeats/6.28318530718,
                 (segment.lengthToStart+dot(offset,axis))/44.0);
    vec2 dx=vec2(dot(uGradient,worldDx),dot(vGradient,worldDx));
    vec2 dy=vec2(dot(uGradient,worldDy),dot(vGradient,worldDy));
    return Q01BarkUv(uv,dx,dy,around*inversesqrt(radial2),axis,uGradient,vGradient);
}

Q01BarkProjection q01BarkProjection(vec3 position,vec3 normal){
    vec3 worldDx=dFdx(position),worldDy=dFdy(position);
    Q01BarkUv unused=Q01BarkUv(vec2(0.0),vec2(0.0),vec2(0.0),
                              vec3(0.0),vec3(0.0),vec3(0.0),vec3(0.0));
    Q01BarkProjection projection=Q01BarkProjection(unused,unused,0.0,0.0);
    int first=0,second=0;
    float best=1.0e6,next=1.0e6;
    for(int i=0;i<q01BarkSegments.length();++i){
        float score=q01BarkScore(q01BarkSegments[i],position,normal);
        if(score<best){
            next=best;second=first;
            best=score;first=i;
        }else if(score<next){
            next=score;second=i;
        }
    }
    Q01BarkSegment segment=q01BarkSegments[first];
    Q01BarkSegment alternate=q01BarkSegments[second];
    vec3 axis=normalize(segment.end-segment.start);
    float endFace=abs(dot(normal,axis));
    projection.weight=(1.0-smoothstep(0.63,0.93,endFace))
                     *(1.0-smoothstep(0.74,1.60,best));
    // A saddle where two distinct limbs compete has no trustworthy
    // cylindrical chart. Restore the authored UV smoothly there.
    float difference=next-best;
    if(segment.limb!=alternate.limb)
        projection.weight*=smoothstep(0.10,0.52,difference);
    if(projection.weight<=0.0)return projection;
    projection.primary=q01BarkCoordinates(segment,position,worldDx,worldDy);
    // Adjacent spans on the same limb use the same circumference and running
    // V length; blend locally through the slight angular difference.
    if(first!=second&&segment.limb==alternate.limb&&difference<0.36){
        projection.secondaryWeight=0.5*(1.0-smoothstep(0.0,0.36,difference));
        projection.secondary=q01BarkCoordinates(alternate,position,worldDx,worldDy);
    }
    return projection;
}

vec2 q01BarkParallax(Q01BarkUv projected,vec3 normal,vec3 view,float confidence){
    float facing=dot(normal,view);
    vec2 size=vec2(textureSize(tex2,0));
    float footprint=max(length(projected.dx*size),length(projected.dy*size));
    float fade=smoothstep(0.14,0.36,facing)
              *(1.0-smoothstep(4.0,18.0,footprint))
              *smoothstep(0.14,0.78,confidence);
    if(fade<=0.0)return projected.uv;

    vec3 tangentView=view-normal*facing;
    vec2 ray=vec2(dot(projected.uGradient,tangentView),dot(projected.vGradient,tangentView));
    ray*=1.38/max(facing,0.30);
    // Center the relative relief field about the original surface plane.
    // The march is on [-0.5,+0.5] of ray, so the final UV shift is <= .018.
    float rayLength=length(ray);
    if(rayLength<1.0e-5)return projected.uv;
    ray*=min(1.0,0.036/rayLength)*fade;
    const int layerCount=5; // One start lookup and at most five advances.
    vec2 current=projected.uv+0.5*ray;
    vec2 stepUV=ray/float(layerCount);
    float previousGap=1.0-textureGrad(tex2,current,projected.dx,projected.dy).a;
    if(previousGap<=0.0)return current;
    for(int layer=1;layer<=layerCount;++layer){
        vec2 next=current-stepUV;
        float rayDepth=float(layer)/float(layerCount);
        float gap=1.0-textureGrad(tex2,next,projected.dx,projected.dy).a-rayDepth;
        if(gap<=0.0){
            float crossing=clamp(previousGap/max(previousGap-gap,1.0e-5),0.0,1.0);
            return mix(current,next,crossing);
        }
        current=next;
        previousGap=gap;
    }
    return current;
}

void q01BarkApplyHeight(inout Q01BarkProjection projection,vec3 normal,vec3 view){
    projection.primary.uv=q01BarkParallax(projection.primary,normal,view,projection.weight);
    if(projection.secondaryWeight>0.0)
        projection.secondary.uv=q01BarkParallax(projection.secondary,normal,view,projection.weight);
}

vec3 q01BarkAlbedo(vec3 original,Q01BarkProjection projection){
    Q01BarkUv p=projection.primary;
    vec3 color=textureGrad(tex0,p.uv,p.dx,p.dy).rgb;
    if(projection.secondaryWeight>0.0){
        Q01BarkUv s=projection.secondary;
        vec3 secondary=textureGrad(tex0,s.uv,s.dx,s.dy).rgb;
        color=mix(color,secondary,projection.secondaryWeight);
    }
    return mix(original,color,projection.weight);
}

Q01WoodDetail q01BarkMappedNormal(vec3 normal,Q01BarkUv projected){
    vec3 around=projected.around-normal*dot(normal,projected.around);
    float around2=dot(around,around);
    if(around2<1.0e-6)return Q01WoodDetail(normal,0.78,1.0);
    around*=inversesqrt(around2);
    vec3 along=cross(normal,around);
    if(dot(along,projected.along)<0.0)along=-along;
    vec3 sampleColor=textureGrad(tex2,projected.uv,projected.dx,projected.dy).rgb;
    vec2 slope=woodNormalSlope(sampleColor.rg);
    slope*=min(1.0,1.12/max(length(slope),1.0e-4));
    vec2 size=vec2(textureSize(tex2,0));
    float footprint=max(length(projected.dx*size),length(projected.dy*size));
    float stable=mix(1.0,0.20,smoothstep(4.0,24.0,footprint));
    vec3 bump=(around*slope.x+along*slope.y)*p4_normal_map.x*stable;
    return Q01WoodDetail(normalize(normal+bump),clamp(sampleColor.b,0.49,0.97),1.0);
}

Q01WoodDetail q01BarkRelief(Q01WoodDetail original,vec3 normal,Q01BarkProjection projection){
    Q01WoodDetail detail=q01BarkMappedNormal(normal,projection.primary);
    if(projection.secondaryWeight>0.0){
        Q01WoodDetail other=q01BarkMappedNormal(normal,projection.secondary);
        detail.normal=normalize(mix(detail.normal,other.normal,projection.secondaryWeight));
        detail.roughness=mix(detail.roughness,other.roughness,projection.secondaryWeight);
    }
    detail.normal=normalize(mix(original.normal,detail.normal,projection.weight));
    detail.roughness=mix(original.roughness,detail.roughness,projection.weight);
    detail.weight=mix(original.weight,1.0,projection.weight);
    return detail;
}

float q01BarkSheen(float base,vec3 normal,vec3 view,vec3 light,float incident,float roughness,float daylight){
    float facing=clamp(dot(normal,view),0.0,1.0);
    vec3 halfAngle=light+view;
    halfAngle*=inversesqrt(max(dot(halfAngle,halfAngle),1.0e-8));
    float nDotHalf=max(dot(normal,halfAngle),0.0);
    float broad=pow(nDotHalf,mix(15.0,4.0,roughness));
    float shoulder=0.032*broad*incident*smoothstep(0.0,0.35,facing)*daylight;
    return min(0.082,base+shoulder);
}
#endif
)"
