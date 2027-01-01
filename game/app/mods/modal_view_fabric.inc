// Optional bounded FP32 neighbourhood optimizer, shared by all passengers.
// NeDO Flight (Apache-2.0): portable row-major evaluation; see author-supplied
// NOTICE and licence in the resource package. The graph follows garment bones,
// not skin vertices: a fixed node budget keeps work independent of DFF size.
struct DrapeModel {
    struct Layer {unsigned n{},k{};std::vector<float> w,b;};
    std::array<Layer,12> layers;
    void open(const std::string& path){
        auto resource=gameResources.open(path);
        constexpr unsigned shape[][2]={{96,9},{96,96},{96,1},{96,96},{96,1},{384,96},
                {96,384},{96,1},{96,96},{3,96},{96,96},{3,96}};
        constexpr std::size_t bytes=454296;
        if(!resource || resource.size!=bytes)throw std::runtime_error("wrong drape resource size");
        auto src=resource.bytes(bytes);std::size_t index=0;
        auto read=[&](std::vector<float>& v,unsigned count){
            v.resize(count);
            for(float& f:v){
                std::uint32_t bits=0;
                for(unsigned j=0;j<4;j++)bits|=std::uint32_t(std::uint8_t(src.at(index++)))<<(j*8);
                f=std::bit_cast<float>(bits);
                if(!(std::abs(f)<=1e4f))throw std::runtime_error("invalid drape coefficient");
            }
        };
        unsigned i=0;
        for(auto& l:layers){
            l.n=shape[i][0];l.k=shape[i++][1];
            read(l.w,l.n*l.k);read(l.b,l.n);
        }
        if(index!=bytes)throw std::runtime_error("wrong drape shape");
    }
    void dense(unsigned i,const float* src,float* dest,bool residual=false)const{
        const auto& l=layers[i];
        for(unsigned r=0;r<l.n;r++){
            float v=l.b[r];
            auto* row=l.w.data()+r*l.k;
            for(unsigned j=0;j<l.k;j++)v+=row[j]*src[j];
            dest[r]=v+(residual?dest[r]:0.f);
        }
    }
    using Row=std::array<float,96>;
    static void activate(Row& v){for(auto& n:v)n/=1.f+std::exp(-n);}
    Row normalized(unsigned i,const Row& v)const{
        Row out{};
        float m=0,q=0;
        for(auto f:v)m+=f/96.f;
        for(auto f:v)q+=(f-m)*(f-m);
        float inv=1.f/std::sqrt(q/96.f+1.e-5f);
        for(unsigned j=0;j<96;j++)out[j]=(v[j]-m)*inv*layers[i].w[j]+layers[i].b[j];
        return out;
    }
};
struct DrapeState {
    using Row=DrapeModel::Row;
    const DrapeModel* model{};
    static constexpr unsigned limit=6;
    std::array<Vec,limit> history{},delta{},offset{};
    Vec logarithm{};
    float next{};
    void update(float time,float speed,float turn,float phase,unsigned count){
        if(!model || !count || time<next)return;
        next=time+.08f;
        const unsigned n=std::min(count,limit);
        // Each refresh solves one damped garment step in metres. Edges
        // constrain adjacent strands and the animated rig anchors each root.
        history={};delta={};logarithm.fill(-9.21034037f);
        for(unsigned pass=0;pass<3;pass++){
            std::array<Vec,limit> grad{};
            float q=0;
            for(unsigned i=0;i<n;i++){
                Vec force{turn*.008f,.004f,speed*(.010f+.003f*std::sin(phase*2.35f+i*.73f))};
                for(unsigned j=0;j<3;j++){
                    float x=offset[i][j];
                    grad[i][j]=force[j]+x+.22f*(2*x-offset[i?i-1:i][j]-offset[std::min(n-1,i+1)][j]);
                    q+=grad[i][j]*grad[i][j];
                }
            }
            const float inv=1.f/std::sqrt(std::max(1.e-25f,q/(3*n)));
            std::array<Row,limit> hidden{},normed{};
            for(unsigned i=0;i<n;i++){
                float input[9];
                for(unsigned j=0;j<3;j++){
                    input[j]=10*std::tanh(.1f*grad[i][j]*inv);
                    input[3+j]=10*std::tanh(.1f*history[i][j]*inv);
                    input[6+j]=10*std::tanh(.1f*delta[i][j]*std::exp(-logarithm[j]));
                }
                history[i]=grad[i];
                Row x{};model->dense(0,input,x.data());model->activate(x);
                model->dense(1,x.data(),hidden[i].data());
                normed[i]=model->normalized(2,hidden[i]);
            }
            Row pooled{};
            for(unsigned i=0;i<n;i++){
                Row x{};
                auto a=i?i-1:i,b=std::min(n-1,i+1);
                for(unsigned k=a;k<=b;k++)for(unsigned j=0;j<96;j++)x[j]+=normed[k][j]/float(b-a+1);
                model->dense(3,x.data(),hidden[i].data(),true);
                x=model->normalized(4,hidden[i]);
                std::array<float,384> wide{};
                model->dense(5,x.data(),wide.data());
                for(float& v:wide)v*=.5f*(1.f+std::tanh(.79788456f*v*(1.f+.044715f*v*v)));
                model->dense(6,wide.data(),hidden[i].data(),true);
                hidden[i]=model->normalized(7,hidden[i]);
                for(unsigned j=0;j<96;j++)pooled[j]+=hidden[i][j]/float(n);
            }
            Row feature{};Vec gain{};
            model->dense(10,pooled.data(),feature.data());model->activate(feature);
            model->dense(11,feature.data(),gain.data());
            for(unsigned j=0;j<3;j++)logarithm[j]=std::max(-20.f,logarithm[j]+2*std::tanh(.5f*gain[j])-1);
            for(unsigned i=0;i<n;i++){
                model->dense(8,hidden[i].data(),feature.data());model->activate(feature);
                model->dense(9,feature.data(),delta[i].data());
                float square=0;
                for(unsigned j=0;j<3;j++){
                    auto& v=delta[i][j];v=std::tanh(v)*std::exp(logarithm[j]);square+=v*v;
                }
                if(!std::isfinite(square))throw std::runtime_error("invalid drape result");
                float factor=.015f/std::max(.015f,std::sqrt(square));
                for(unsigned j=0;j<3;j++){
                    delta[i][j]*=factor;
                    offset[i][j]=std::clamp(offset[i][j]+delta[i][j],-.025f,.025f);
                }
            }
        }
    }
};
