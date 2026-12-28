#pragma once
#include "gpu.hpp"
namespace forge {
struct Camera { V4 projection, angles, target; };
static_assert(sizeof(Camera)==48);
inline V4 frameCenter(const Particle* p,uint32_t count){
    V4 low=p[0].positionMass,high=low;
    for(uint32_t i=1;i<count;++i){auto x=p[i].positionMass; low.x=std::min(low.x,x.x); low.y=std::min(low.y,x.y); low.z=std::min(low.z,x.z); high.x=std::max(high.x,x.x); high.y=std::max(high.y,x.y); high.z=std::max(high.z,x.z);}
    return {(low.x+high.x)*0.5f,(low.y+high.y)*0.5f,(low.z+high.z)*0.5f,0};
}
inline Camera cameraFor(int width,int height,float yaw,float pitch,float zoom,int view,bool bare,V4 target={}){
    const float aspect=float(std::max(1,height))/std::max(1,width);
    return {{aspect,2.45f/std::max(1.f,aspect),std::clamp(zoom,3.8f,22.f),float(view)},
            {yaw,pitch,bare?1.f:0.f,bare?0.021f:0.115f},target};
}
class ParticleDraw {
    Gpu* gpu{};
    VkPipelineLayout layout{};
    VkPipeline pipeline{}, guidePipeline{}, surfacePipeline{};
    VkPipelineLayout surfaceLayout{};
    VkDescriptorSetLayout surfaceDescriptors{};
    VkDescriptorPool surfacePool{};
    VkDescriptorSet surfaceSet{};
    VkSampler sampler{};
    VkImage matterImage{};
    VkImageView matterView{};
    VkDeviceMemory matterMemory{};
    VkExtent2D matterExtent{};
    VkFormat outputFormat{};
    bool matterReady{};
    void destroyMatter();
    void transitionMatter(VkImageLayout before,VkImageLayout after,VkPipelineStageFlags src,VkAccessFlags sa,VkPipelineStageFlags dst,VkAccessFlags da);
    VkBuffer guideBuffer{};
    VkDeviceMemory guideMemory{};
    void* guideMapped{};
    uint32_t guideCount{};
public:
    ParticleDraw()=default;
    ParticleDraw(const ParticleDraw&)=delete;
    ParticleDraw& operator=(const ParticleDraw&)=delete;
    ~ParticleDraw(){reset();}
    void init(Gpu& owner,VkFormat format);
    void reset();
    void resize(VkExtent2D extent);
    void setGuide(const std::vector<V4>& points);
    void record(VkExtent2D extent,VkImageView color,VkImageView depth,const Camera& camera,bool showGuide=false);
};
}
