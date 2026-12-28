#include "draw.hpp"
#include "guide.hpp"
#include <fstream>
#include <filesystem>
#include <iostream>
#include <array>
#include <algorithm>

using namespace forge;
struct Image {
    Gpu& gpu; VkImage image{}; VkDeviceMemory memory{}; VkImageView view{};
    explicit Image(Gpu& g):gpu(g){}
    ~Image(){if(view)vkDestroyImageView(gpu.device,view,nullptr);if(image)vkDestroyImage(gpu.device,image,nullptr);if(memory)vkFreeMemory(gpu.device,memory,nullptr);}
    void create(VkExtent2D extent,VkFormat format,VkImageUsageFlags usage,VkImageAspectFlags aspect){
        VkImageCreateInfo c{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        c.imageType=VK_IMAGE_TYPE_2D;c.format=format;c.extent={extent.width,extent.height,1};c.mipLevels=1;c.arrayLayers=1;
        c.samples=VK_SAMPLE_COUNT_1_BIT;c.tiling=VK_IMAGE_TILING_OPTIMAL;c.usage=usage;c.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
        check(vkCreateImage(gpu.device,&c,nullptr,&image),"test image");
        VkMemoryRequirements req{};vkGetImageMemoryRequirements(gpu.device,image,&req);
        VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};a.allocationSize=req.size;
        a.memoryTypeIndex=gpu.memoryType(req.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        check(vkAllocateMemory(gpu.device,&a,nullptr,&memory),"test image memory");
        check(vkBindImageMemory(gpu.device,image,memory,0),"test image bind");
        VkImageViewCreateInfo v{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};v.image=image;v.viewType=VK_IMAGE_VIEW_TYPE_2D;v.format=format;v.subresourceRange={aspect,0,1,0,1};
        check(vkCreateImageView(gpu.device,&v,nullptr,&view),"test image view");
    }
    void transition(VkImageAspectFlags aspect,VkImageLayout before,VkImageLayout after,VkPipelineStageFlags src,VkAccessFlags sa,VkPipelineStageFlags dst,VkAccessFlags da){
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};b.image=image;b.oldLayout=before;b.newLayout=after;b.srcAccessMask=sa;b.dstAccessMask=da;
        b.srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.subresourceRange={aspect,0,1,0,1};
        vkCmdPipelineBarrier(gpu.command,src,dst,0,0,nullptr,0,nullptr,1,&b);
    }
};
struct Readback {
    Gpu& gpu;VkBuffer buffer{};VkDeviceMemory memory{};void* mapped{};
    explicit Readback(Gpu& g):gpu(g){}
    ~Readback(){if(mapped)vkUnmapMemory(gpu.device,memory);if(buffer)vkDestroyBuffer(gpu.device,buffer,nullptr);if(memory)vkFreeMemory(gpu.device,memory,nullptr);}
    void create(VkDeviceSize size){
        VkBufferCreateInfo c{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};c.size=size;c.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT;c.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
        check(vkCreateBuffer(gpu.device,&c,nullptr,&buffer),"readback buffer");
        VkMemoryRequirements req{};vkGetBufferMemoryRequirements(gpu.device,buffer,&req);
        VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};a.allocationSize=req.size;a.memoryTypeIndex=gpu.memoryType(req.memoryTypeBits,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        check(vkAllocateMemory(gpu.device,&a,nullptr,&memory),"readback memory");check(vkBindBufferMemory(gpu.device,buffer,memory,0),"readback bind");
        check(vkMapMemory(gpu.device,memory,0,VK_WHOLE_SIZE,0,&mapped),"readback map");
    }
};
struct Bounds { int left=100000,right=-1,top=100000,bottom=-1,count=0; void add(int x,int y){left=std::min(left,x);right=std::max(right,x);top=std::min(top,y);bottom=std::max(bottom,y);++count;} };
struct Result { uint64_t hash{}; Bounds earth,impactor; };
Result picture(Gpu& gpu,ParticleDraw& draw,int w,int h,int mode,bool bare,const char* name,bool guide=false){
    VkExtent2D e{uint32_t(w),uint32_t(h)};
    Image color(gpu),depth(gpu);Readback read(gpu);
    color.create(e,VK_FORMAT_R8G8B8A8_SRGB,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT,VK_IMAGE_ASPECT_COLOR_BIT);
    depth.create(e,VK_FORMAT_D32_SFLOAT,VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,VK_IMAGE_ASPECT_DEPTH_BIT);
    read.create(VkDeviceSize(w)*h*4);
    draw.resize(e);
    gpu.begin();
    gpu.barrier(VK_PIPELINE_STAGE_HOST_BIT|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_HOST_WRITE_BIT|VK_ACCESS_SHADER_WRITE_BIT,VK_PIPELINE_STAGE_VERTEX_SHADER_BIT,VK_ACCESS_SHADER_READ_BIT);
    color.transition(VK_IMAGE_ASPECT_COLOR_BIT,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,0,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
    depth.transition(VK_IMAGE_ASPECT_DEPTH_BIT,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,0,VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
    const auto target=frameCenter(gpu.particles(),gpu.size());
    draw.record(e,color.view,depth.view,cameraFor(w,h,0,0,6.5f,mode,bare,target),guide);
    color.transition(VK_IMAGE_ASPECT_COLOR_BIT,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_ACCESS_TRANSFER_READ_BIT);
    VkBufferImageCopy region{};region.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};region.imageExtent={e.width,e.height,1};
    vkCmdCopyImageToBuffer(gpu.command,color.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,read.buffer,1,&region);
    gpu.barrier(VK_PIPELINE_STAGE_TRANSFER_BIT,VK_ACCESS_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_HOST_BIT,VK_ACCESS_HOST_READ_BIT);
    gpu.submit();
    const auto* bytes=static_cast<const uint8_t*>(read.mapped);
    Result result;result.hash=1469598103934665603ull;
    std::ofstream ppm(std::string("pictures/")+name+".ppm",std::ios::binary);
    ppm<<"P6\n"<<w<<" "<<h<<"\n255\n";
    // Bodies are separated along x at t=0. The empty gap lies around 64% of the image width
    // in landscape; use the projected physical midpoint of their initial centers instead.
    const auto c=cameraFor(w,h,0,0,6.5f,mode,bare,target);
    const double mid=(3.1*(1.0-.12)/(2*(1.0+.12)));
    const int split=int((0.5+0.5*(mid-target.x)*c.projection.x*c.projection.y/c.projection.z)*w);
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){
        const auto* p=bytes+(y*w+x)*4;
        ppm.write(reinterpret_cast<const char*>(p),3);
        for(int i=0;i<3;++i){result.hash^=p[i];result.hash*=1099511628211ull;}
        if(p[0]>4||p[1]>4||p[2]>4)(x<split?result.earth:result.impactor).add(x,y);
    }
    if(!ppm) throw std::runtime_error("Cannot write rendered picture");
    return result;
}
void spherical(const Bounds& b,const char* which){
    if(b.count<50)throw std::runtime_error(std::string(which)+" not visible");
    double ratio=double(b.right-b.left+1)/(b.bottom-b.top+1);
    std::cout<<which<<" silhouette ratio="<<ratio<<" pixels="<<b.count<<"\n";
    if(ratio<0.80||ratio>1.25)throw std::runtime_error(std::string(which)+" flattened in rendered view");
}
int main(){
    try{
        std::filesystem::create_directories("pictures");
        Gpu gpu;gpu.init(2048,"sync");ParticleDraw draw;draw.init(gpu,VK_FORMAT_R8G8B8A8_SRGB);
        std::array<std::pair<int,int>,3> dims{{{720,400},{400,720},{500,460}}};
        const char* names[]={"wide","tall","fold"};
        for(size_t i=0;i<dims.size();++i){
            auto r=picture(gpu,draw,dims[i].first,dims[i].second,0,false,names[i]);
            spherical(r.earth,"Earth");spherical(r.impactor,"Impactor");
        }
        std::array<uint64_t,5> hashes{};
        for(int mode=0;mode<4;++mode){
            std::string name="view-"+std::to_string(mode);
            auto r=picture(gpu,draw,500,460,mode,false,name.c_str());hashes[mode]=r.hash;
        }
        auto bare=picture(gpu,draw,500,460,0,true,"bare");hashes[4]=bare.hash;
        for(int i=0;i<5;++i)for(int j=0;j<i;++j)if(hashes[i]==hashes[j])throw std::runtime_error("View control produced identical picture");
        draw.setGuide(makeGuide(Setup{}).lines);
        auto guide=picture(gpu,draw,500,460,0,false,"approach-guide",true);
        if(guide.hash==hashes[0])throw std::runtime_error("Guide did not draw");
        if(gpu.errors())throw std::runtime_error("Rendered view validation errors");
        std::cout<<"9 actual Vulkan pictures, 6 spherical silhouette checks, 5 distinct views, zero validation errors\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
