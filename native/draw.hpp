#pragma once
#include "gpu.hpp"
namespace forge {
struct Camera { V4 projection, angles; };
static_assert(sizeof(Camera)==32);
inline Camera cameraFor(int width,int height,float yaw,float pitch,float zoom,int view,bool bare){
    const float aspect=float(std::max(1,height))/std::max(1,width);
    return {{aspect,2.7f/std::max(1.f,aspect),std::clamp(zoom,3.8f,22.f),float(view)},
            {yaw,pitch,bare?1.f:0.f,bare?0.021f:0.115f}};
}
class ParticleDraw {
    Gpu* gpu{};
    VkPipelineLayout layout{};
    VkPipeline pipeline{};
public:
    ParticleDraw()=default;
    ParticleDraw(const ParticleDraw&)=delete;
    ParticleDraw& operator=(const ParticleDraw&)=delete;
    ~ParticleDraw(){reset();}
    void init(Gpu& owner,VkFormat format);
    void reset();
    void record(VkExtent2D extent,VkImageView color,VkImageView depth,const Camera& camera);
};
}
