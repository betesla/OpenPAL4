// Neutral daylight. Only the sky uses a camera ray; all light and vegetation
// depend on surface position so they remain registered when the camera moves.
const vec3 skylight=vec3(.636,.815,1.);
const vec3 horizon=vec3(.144,.289,.485);

vec3 skyRadiance(vec3 ray){
    float altitude=smoothstep(.025,.62,max(ray.z,0.));
    vec3 sky=mix(vec3(.49,.79,1.55),vec3(.040,.181,.76),altitude);
    vec2 plane=ray.xy/max(.09,ray.z);
    vec2 q=mat2(1.,-.27,.26,1.)*plane*vec2(3.51,8.45);
    q+=.52*vec2(noise(q*2.55),noise(q*2.87))+.17*noise(q*7.);
    float cirrus=noise(q+noise(q*.44)*2.7)*.54+noise(q*2.2)*.30+noise(q*5.7)*.16;
    sky+=vec3(.139,.151,.124)*smoothstep(.49,.86,cirrus)*smoothstep(.09,.31,ray.z);
    float mu=max(0.,dot(ray,sunDirection()));
    return sky+vec3(1.,.833,.62)*(.178*pow(mu,11.)+1.24*pow(mu,146.));
}

// World-space hemisphere probes against the opaque camera depth. Shadows
// follow the final wind deformation, including grass and cut-out leaves.
// Stable, non-random sample directions keep fine foliage free of dither.
float contactVisibility(vec3 n,float distanceToEye){
    if(distanceToEye>24. || f.flags.y!=0.)return 1.;
    vec3 tangent=normalize(cross(abs(n.z)<.98?vec3(0,0,1):vec3(1,0,0),n));
    vec3 bitangent=cross(n,tangent);
    float sum=0.;
    const int samples=16;
    vec2 axis=vec2(1.,0.);
    float reach=clamp(distanceToEye*.04,.21,.55);
    for(int i=0;i<samples;i++){
        float u=(float(i)+.5)/float(samples);
        float radius=reach*(.17+.83*fract(u*5.));
        vec3 offset=(tangent*axis.x+bitangent*axis.y)*sqrt(u)+n*sqrt(1.-u);
        vec3 probe=world+offset*radius;
        vec4 cp=f.vp*vec4(probe,1.);
        vec2 uv=.5+.5*cp.xy/max(cp.w,.001);
        if(all(greaterThan(uv,vec2(0.)))&&all(lessThan(uv,vec2(1.)))){
            vec2 packed=texelFetch(sceneAux,ivec2(uv*textureSize(sceneAux,0)),0).rg;
            float delta=length(probe-f.eyeTime.xyz)-128.*dot(packed,vec2(1.,1./255.));
            float soft=1.-smoothstep(radius,reach*2.3,delta);
            sum+=smoothstep(.016,.052,delta)*soft;
        }
        axis=mat2(-.73737,.67549,-.67549,-.73737)*axis;
    }
    return 1.-smoothstep(0.,.84,sum/float(samples))*.78*(1.-smoothstep(18.,24.,distanceToEye));
}

// Refract sunlight entering the stream. Caustics focus direct irradiance
// only; neither a shadowed stream bed nor the sky contribution emits light.
vec3 lightThroughWater(vec3 p,float t){
    if(p.z>=0.)return vec3(1.);
    vec3 underwater=-refract(-sunDirection(),vec3(0.,0.,1.),1./1.333);
    float path=-p.z/max(.1,underwater.z);
    vec2 hit=p.xy+underwater.xy*path;
    float drift=noise(hit*2.5+vec2(.07,.27)*t);
    float lattice=noise(hit*5.1+.78*drift-vec2(.13,.32)*t);
    float line=1.-smoothstep(.009,.071,abs(lattice-.5));
    return exp(-path*vec3(.63,.32,.25))*(.71+.12*drift+.94*line);
}

// Compute separate sky, surface bounce, sun and canopy transmission terms.
// No per-species additive colour or post-tonemap fill.
vec3 brdf(vec3 albedo,vec3 n,vec3 eye,float r,float transmission,float localAO){
    vec3 sun=sunDirection();
    float ao=visibility.x;
    // The artist's stored fallback visibility is only valid near its baked
    // sun direction. Outside the map, transition to a sky-access estimate.
    float bakeAligned=smoothstep(.88,.999,dot(sun,normalize(vec3(-.641,.378,.668))));
    float shadow=solarVisibility(sceneImage,world,mix(sqrt(ao),visibility.y,bakeAligned));
    float cosL=dot(n,sun),nl=sat(cosL);
    float nv=max(.045,dot(n,eye));
    vec3 h=normalize(sun+eye);
    float nh=max(dot(n,h),0.);
    float a2=pow(max(r,.24),4.);
    float d=nh*nh*(a2-1.)+1.;
    float D=a2/(3.141593*d*d);
    float k=(r+1.)*(r+1.)*.125;
    float F=.032+.968*pow(sat(1.-dot(h,eye)),5.);
    float spec=D*F/(4.*mix(nv,1.,k)*mix(nl,1.,k));

    // A horizontal leaf can see sky on the reverse side even when its
    // camera-facing normal points down. Deep cavities retain occlusion.
    float open=sqrt(max(.0,ao));
    float skyFactor=sat(.49+.48*n.z+transmission*.28*max(0.,-n.z));
    vec3 dome=mix(vec3(.294,.335,.23),vec3(.496,.74,.957),skyFactor);
    float visibleSky;
    vec3 bounced=reflectedLight(probeAtlas,world,n,visibleSky);
    float skyMask=mix(.105,.67,ao*.58+.42*open)*mix(.53,1.17,visibleSky);
    vec3 irradiance=dome*skyMask;
    // Interpolate between baked local transfer and the live broad lobe,
    // rather than summing the same sunlight twice. Off-axis bakes only
    // provide a weak diffuse floor, never a second directional shadow.
    vec3 baked=indirect*mix(.27,1.44,bakeAligned)*vec3(1.09,1.04,.96);
    vec3 live=bounced*sunlightRGB()*mix(.60,3.45,open);
    irradiance+=mix(baked,.52*baked+live,f.options.w);
    float hemi=smoothstep(-.38,.81,reflect(-eye,n).z);
    vec3 env=hemi*skylight*(.026+.46*pow(1.-nv,5.))*open*mix(.32,1.21,visibleSky)*pow(1.-r,1.65);
    vec3 diffuse=albedo*irradiance+env;

    float grazing=pow(1.-sat(nv),2.);
    float forward=pow(sat(dot(-eye,sun)),4.);
    float wrap=transmission*.17*(1.-abs(cosL));
    float through=transmission*sat(.17-cosL)*(.53+.68*grazing+1.294*forward);
    vec3 direct=albedo*(nl+wrap+vec3(1.41,1.12,.64)*through);
    // A broad directional sheen separates sunlit ridges of blades and bark.
    float sheen=pow(1.-sat(nv),3.)*sat(.26+cosL);
    direct+=min(.56,spec)*nl*.96+vec3(.136,.127,.102)*sheen*(.39+transmission);
    vec3 key=sunlightRGB()*shadow*lightThroughWater(world,f.eyeTime.w);
    return diffuse*localAO+key*mix(.67,1.,localAO)*direct;
}

// Blend independent planar tangent slopes in world units. Never stretch a
// cliff's scan down to pebble scale or replace its photographed colour.
void microRelief(vec3 p, inout vec3 n, inout vec3 stone, float cover){
    vec3 weights=pow(abs(n),vec3(4.));
    weights/=max(1e-5,dot(weights,vec3(1.)));
    vec3 scan=weights.x*texture(mineral,p.yz,-.56).rgb+
              weights.y*texture(mineral,p.xz,-.56).rgb+
              weights.z*texture(mineral,p.xy,-.56).rgb;
    vec2 x=texture(mineralNormal,p.yz,-.56).xy*2.-1.;
    vec2 y=texture(mineralNormal,p.xz,-.56).xy*2.-1.;
    vec2 z=texture(mineralNormal,p.xy,-.56).xy*2.-1.;
    vec3 slopes=weights.x*vec3(0,x)+weights.y*vec3(y.x,0,y.y)+weights.z*vec3(z,0);
    float contrast=dot(scan,vec3(.25,.6,.15))-.42;
    stone*=1.+contrast*mix(1.14,1.34,cover);
    n=normalize(n+slopes*.79);
}

void granite(inout vec3 albedo,inout float rough,inout vec3 n){
    // The object-space scan carries grain and joints. Do not tile that scan
    // on top of itself or overlay small procedural cracks.
    float value=dot(albedo,vec3(.24,.67,.09));
    vec3 stone=mix(vec3(value),albedo,.23)*vec3(.657,.754,.862)+.022;
    vec2 p=world.xy+world.z*vec2(.65,.38);
    float clumps=.33*noise(p*1.39)+.29*noise(p*4.1)+.21*noise(p*11.)+.17*noise(p*32.);
    float ledge=smoothstep(.18,.9,n.z);
    float cracks=(1.-visibility.x)*.185;
    float scanMoss=smoothstep(.0,.093,albedo.g-max(albedo.r,albedo.b));
    float moss=smoothstep(.656,.799,clumps+.141*ledge+cracks+.113*scanMoss)*smoothstep(.01,.34,world.z);
    vec3 carpet=vec3(.024,.064,.012)*(.51+value*2.5);
    // Seepage is local to the channel. Darken the recess behind the
    // falling streams, leaving the rest of the cliff dry.
    float runoff=(1.-smoothstep(2.12,3.38,abs(world.x+.61)))*
        smoothstep(-2.8,-.5,world.y)*(1.-smoothstep(2.1,4.3,world.y))*
        (1.-smoothstep(9.95,10.86,world.z));
    stone*=1.-.67*runoff;
    float wet=1.-smoothstep(.01,.33,world.z+.13*(clumps-.5));
    albedo=mix(stone*.93,carpet,moss*.93)*mix(1.,.51,wet);
    rough=mix(mix(max(.64,rough),.94,moss),.31,max(wet,runoff*.71));
    if(f.options.x>.5)microRelief(world*.59,n,albedo,moss);
}

vec3 foliage(vec3 albedo,float variant){
    float lum=dot(albedo,vec3(.24,.67,.09));
    if(variant==5.)return albedo*mix(vec3(.22,.31,.16),vec3(1.14,1.12,.81),smoothstep(.03,.91,st.y));
    if(variant==6.)return albedo*vec3(.68,.947,.93)/(1.+1.09*lum);
    if(variant==4.)return albedo; // Individual red maple blades carry their own autumn colours.
    // The legacy maple uses the leaf scan as a lightness/vein mask.
    if(variant==1.)return vec3(2.61,.292,.099)*(.097+lum);
    if(variant==2.)return albedo*vec3(1.38,1.37,1.06);
    if(variant==3.)return albedo*vec3(.773,.836,.734)/(1.+.93*lum);
    // Limit reflectance on bright scanned vegetation instead of clipping the
    // yellow channel in sunlit clusters. Retain the original local hue.
    float peak=max(albedo.r,max(albedo.g,albedo.b));
    return albedo*vec3(.927,1.204,1.245)/(1.+1.25*peak);
}
