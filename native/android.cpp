#include "gpu.hpp"
#include "particles_vert.hpp"
#include "particles_frag.hpp"
#include <android/native_window_jni.h>
#include <jni.h>
#include <cmath>
#include <memory>
#include <limits>

namespace forge {
struct Window {
    ANativeWindow* value{};
    ~Window(){if(value) ANativeWindow_release(value);}
};
struct Camera { V4 projection, angles; };
class Session {
public:
    Window window;
    Gpu gpu;
    ~Session(){
        if(gpu.device) {
            vkDeviceWaitIdle(gpu.device);
            destroySwap();
            if(acquired) vkDestroySemaphore(gpu.device,acquired,nullptr);
        }
    }
    void init(JNIEnv* env,jobject surface){
        window.value=ANativeWindow_fromSurface(env,surface);
        gpu.init(2048,"",window.value);
        VkSemaphoreCreateInfo sc{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        check(vkCreateSemaphore(gpu.device,&sc,nullptr,&acquired),"create acquire semaphore");
        recreate();
    }
    void setSetup(int newRevision,Setup s){
        if(revision==newRevision) return;
        gpu.reset(s); revision=newRevision;
    }
    float frame(bool run,float yaw,float pitch,float zoom,int view,bool bare,int width,int height){
        if(width>0 && height>0 && (width!=displayWidth||height!=displayHeight)) {
            displayWidth=width; displayHeight=height; recreate();
        }
        if(!swap && !recreate()) return gpu.time();
        uint32_t index=0;
        VkResult result=vkAcquireNextImageKHR(gpu.device,swap,100000000,acquired,VK_NULL_HANDLE,&index);
        if(result==VK_TIMEOUT||result==VK_NOT_READY) return gpu.time();
        if(result==VK_ERROR_OUT_OF_DATE_KHR){recreate(); return gpu.time();}
        if(result!=VK_SUBOPTIMAL_KHR) check(result,"acquire swapchain image");
        gpu.begin();
        if(run) gpu.encodeStep(0.003f);
        gpu.barrier(VK_PIPELINE_STAGE_HOST_BIT|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            VK_ACCESS_HOST_WRITE_BIT|VK_ACCESS_SHADER_WRITE_BIT,VK_PIPELINE_STAGE_VERTEX_SHADER_BIT,VK_ACCESS_SHADER_READ_BIT);
        transition(images[index],VK_IMAGE_ASPECT_COLOR_BIT,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,0,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
        transition(depth,VK_IMAGE_ASPECT_DEPTH_BIT,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,0,VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
            VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
        VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        color.imageView=views[index]; color.imageLayout=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL; color.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;
        color.storeOp=VK_ATTACHMENT_STORE_OP_STORE; color.clearValue.color={{0.0f,0.0f,0.0f,1.0f}};
        VkRenderingAttachmentInfo dep{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        dep.imageView=depthView; dep.imageLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        dep.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR; dep.storeOp=VK_ATTACHMENT_STORE_OP_DONT_CARE; dep.clearValue.depthStencil={1,0};
        VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
        ri.renderArea.extent=extent; ri.layerCount=1; ri.colorAttachmentCount=1; ri.pColorAttachments=&color; ri.pDepthAttachment=&dep;
        vkCmdBeginRendering(gpu.command,&ri);
        VkViewport viewport{0,0,float(extent.width),float(extent.height),0,1};
        VkRect2D scissor{{0,0},extent};
        vkCmdSetViewport(gpu.command,0,1,&viewport); vkCmdSetScissor(gpu.command,0,1,&scissor);
        const float aspect=displayWidth>0&&displayHeight>0?float(displayHeight)/displayWidth:float(extent.height)/extent.width;
        Camera camera{{aspect,2.7f/std::max(1.f,aspect),std::clamp(zoom,3.8f,22.f),float(view)},
            {yaw,pitch,bare?1.f:0.f,bare?0.021f:0.115f}};
        vkCmdBindPipeline(gpu.command,VK_PIPELINE_BIND_POINT_GRAPHICS,graphics);
        vkCmdBindDescriptorSets(gpu.command,VK_PIPELINE_BIND_POINT_GRAPHICS,graphicsLayout,0,1,&gpu.descriptors,0,nullptr);
        vkCmdPushConstants(gpu.command,graphicsLayout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(camera),&camera);
        vkCmdDraw(gpu.command,6,gpu.size(),0,0);
        vkCmdEndRendering(gpu.command);
        transition(images[index],VK_IMAGE_ASPECT_COLOR_BIT,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,0);
        check(vkEndCommandBuffer(gpu.command),"end frame");
        VkPipelineStageFlags waitStage=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO}; submit.waitSemaphoreCount=1; submit.pWaitSemaphores=&acquired;
        submit.pWaitDstStageMask=&waitStage; submit.commandBufferCount=1; submit.pCommandBuffers=&gpu.command;
        submit.signalSemaphoreCount=1; submit.pSignalSemaphores=&finished[index];
        check(vkQueueSubmit(gpu.queue,1,&submit,VK_NULL_HANDLE),"submit frame");
        VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR}; present.waitSemaphoreCount=1; present.pWaitSemaphores=&finished[index];
        present.swapchainCount=1; present.pSwapchains=&swap; present.pImageIndices=&index;
        result=vkQueuePresentKHR(gpu.queue,&present);
        check(vkQueueWaitIdle(gpu.queue),"wait for frame");
        if(result==VK_ERROR_OUT_OF_DATE_KHR||result==VK_SUBOPTIMAL_KHR) recreate();
        else check(result,"present frame");
        return gpu.time();
    }
private:
    int revision=-1, displayWidth=0, displayHeight=0;
    VkSwapchainKHR swap{};
    VkExtent2D extent{};
    VkFormat format{};
    std::vector<VkImage> images;
    std::vector<VkImageView> views;
    std::vector<VkSemaphore> finished;
    VkSemaphore acquired{};
    VkImage depth{};
    VkDeviceMemory depthMemory{};
    VkImageView depthView{};
    VkPipelineLayout graphicsLayout{};
    VkPipeline graphics{};
    void destroySwap(){
        if(graphics) vkDestroyPipeline(gpu.device,graphics,nullptr);
        if(graphicsLayout) vkDestroyPipelineLayout(gpu.device,graphicsLayout,nullptr);
        if(depthView) vkDestroyImageView(gpu.device,depthView,nullptr);
        if(depth) vkDestroyImage(gpu.device,depth,nullptr);
        if(depthMemory) vkFreeMemory(gpu.device,depthMemory,nullptr);
        for(auto v:views) if(v) vkDestroyImageView(gpu.device,v,nullptr);
        for(auto s:finished) if(s) vkDestroySemaphore(gpu.device,s,nullptr);
        if(swap) vkDestroySwapchainKHR(gpu.device,swap,nullptr);
        graphics=VK_NULL_HANDLE; graphicsLayout=VK_NULL_HANDLE; depthView=VK_NULL_HANDLE;
        depth=VK_NULL_HANDLE; depthMemory=VK_NULL_HANDLE; swap=VK_NULL_HANDLE;
        images.clear(); views.clear(); finished.clear();
    }
    void transition(VkImage image,VkImageAspectFlags aspect,VkImageLayout old,VkImageLayout next,
        VkPipelineStageFlags src,VkAccessFlags sa,VkPipelineStageFlags dst,VkAccessFlags da){
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER}; b.oldLayout=old; b.newLayout=next; b.image=image;
        b.srcAccessMask=sa; b.dstAccessMask=da; b.srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED; b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
        b.subresourceRange={aspect,0,1,0,1};
        vkCmdPipelineBarrier(gpu.command,src,dst,0,0,nullptr,0,nullptr,1,&b);
    }
    VkImageView view(VkImage image,VkFormat fmt,VkImageAspectFlags aspect){
        VkImageViewCreateInfo vc{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO}; vc.image=image; vc.viewType=VK_IMAGE_VIEW_TYPE_2D; vc.format=fmt;
        vc.subresourceRange={aspect,0,1,0,1}; VkImageView result{};
        check(vkCreateImageView(gpu.device,&vc,nullptr,&result),"create image view"); return result;
    }
    bool recreate(){
        check(vkDeviceWaitIdle(gpu.device),"wait for resize"); destroySwap();
        VkSurfaceCapabilitiesKHR caps{}; check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu.physical,gpu.surface,&caps),"surface capabilities");
        extent=caps.currentExtent;
        if(extent.width==UINT32_MAX){
            extent.width=std::clamp(uint32_t(std::max(0,ANativeWindow_getWidth(window.value))),caps.minImageExtent.width,caps.maxImageExtent.width);
            extent.height=std::clamp(uint32_t(std::max(0,ANativeWindow_getHeight(window.value))),caps.minImageExtent.height,caps.maxImageExtent.height);
        }
        if(!extent.width||!extent.height) return false;
        uint32_t count=0; check(vkGetPhysicalDeviceSurfaceFormatsKHR(gpu.physical,gpu.surface,&count,nullptr),"surface format count");
        if(!count) throw std::runtime_error("No surface formats");
        std::vector<VkSurfaceFormatKHR> formats(count);
        check(vkGetPhysicalDeviceSurfaceFormatsKHR(gpu.physical,gpu.surface,&count,formats.data()),"surface formats");
        VkSurfaceFormatKHR selected=formats.front();
        for(auto f:formats) if(f.format==VK_FORMAT_R8G8B8A8_SRGB||f.format==VK_FORMAT_B8G8R8A8_SRGB){selected=f; break;}
        if(selected.format==VK_FORMAT_UNDEFINED) selected.format=VK_FORMAT_R8G8B8A8_UNORM;
        format=selected.format;
        VkSwapchainCreateInfoKHR sc{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        sc.surface=gpu.surface; sc.minImageCount=caps.minImageCount+1;
        if(caps.maxImageCount) sc.minImageCount=std::min(sc.minImageCount,caps.maxImageCount);
        sc.imageFormat=format; sc.imageColorSpace=selected.colorSpace; sc.imageExtent=extent; sc.imageArrayLayers=1;
        sc.imageUsage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT; sc.imageSharingMode=VK_SHARING_MODE_EXCLUSIVE;
        sc.preTransform=(caps.supportedTransforms&VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR)?VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR:caps.currentTransform; sc.presentMode=VK_PRESENT_MODE_FIFO_KHR; sc.clipped=VK_TRUE;
        for(auto alpha:{VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR,VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR})
            if(caps.supportedCompositeAlpha&alpha){sc.compositeAlpha=alpha; break;}
        check(vkCreateSwapchainKHR(gpu.device,&sc,nullptr,&swap),"create swapchain");
        check(vkGetSwapchainImagesKHR(gpu.device,swap,&count,nullptr),"swapchain image count");
        images.resize(count); views.resize(count); finished.resize(count);
        check(vkGetSwapchainImagesKHR(gpu.device,swap,&count,images.data()),"swapchain images");
        VkSemaphoreCreateInfo sem{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        for(uint32_t i=0;i<count;++i){
            views[i]=view(images[i],format,VK_IMAGE_ASPECT_COLOR_BIT);
            check(vkCreateSemaphore(gpu.device,&sem,nullptr,&finished[i]),"present semaphore");
        }
        VkImageCreateInfo di{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO}; di.imageType=VK_IMAGE_TYPE_2D; di.format=VK_FORMAT_D32_SFLOAT;
        di.extent={extent.width,extent.height,1}; di.mipLevels=1; di.arrayLayers=1; di.samples=VK_SAMPLE_COUNT_1_BIT;
        di.tiling=VK_IMAGE_TILING_OPTIMAL; di.usage=VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT; di.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
        check(vkCreateImage(gpu.device,&di,nullptr,&depth),"depth image");
        VkMemoryRequirements req{}; vkGetImageMemoryRequirements(gpu.device,depth,&req);
        VkMemoryAllocateInfo mem{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO}; mem.allocationSize=req.size;
        mem.memoryTypeIndex=gpu.memoryType(req.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        check(vkAllocateMemory(gpu.device,&mem,nullptr,&depthMemory),"depth memory");
        check(vkBindImageMemory(gpu.device,depth,depthMemory,0),"bind depth"); depthView=view(depth,VK_FORMAT_D32_SFLOAT,VK_IMAGE_ASPECT_DEPTH_BIT);
        createGraphics();
        return true;
    }
    void createGraphics(){
        VkPushConstantRange range{VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(Camera)};
        VkPipelineLayoutCreateInfo lc{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO}; lc.setLayoutCount=1; lc.pSetLayouts=&gpu.layout;
        lc.pushConstantRangeCount=1; lc.pPushConstantRanges=&range; check(vkCreatePipelineLayout(gpu.device,&lc,nullptr,&graphicsLayout),"graphics layout");
        VkShaderModule vs=gpu.shader(particles_vert,sizeof(particles_vert)), fs=gpu.shader(particles_frag,sizeof(particles_frag));
        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0]={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}; stages[0].stage=VK_SHADER_STAGE_VERTEX_BIT; stages[0].module=vs; stages[0].pName="main";
        stages[1]={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}; stages[1].stage=VK_SHADER_STAGE_FRAGMENT_BIT; stages[1].module=fs; stages[1].pName="main";
        VkPipelineVertexInputStateCreateInfo vertex{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO}; assembly.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO}; vp.viewportCount=1; vp.scissorCount=1;
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.polygonMode=VK_POLYGON_MODE_FILL; rs.cullMode=VK_CULL_MODE_NONE; rs.frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE; rs.lineWidth=1;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO}; ms.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
        VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        ds.depthTestEnable=VK_TRUE; ds.depthWriteEnable=VK_TRUE; ds.depthCompareOp=VK_COMPARE_OP_LESS_OR_EQUAL;
        VkPipelineColorBlendAttachmentState attachment{}; attachment.colorWriteMask=0xf;
        VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO}; blend.attachmentCount=1; blend.pAttachments=&attachment;
        VkDynamicState dynamic[]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO}; dyn.dynamicStateCount=2; dyn.pDynamicStates=dynamic;
        VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO}; rendering.colorAttachmentCount=1;
        rendering.pColorAttachmentFormats=&format; rendering.depthAttachmentFormat=VK_FORMAT_D32_SFLOAT;
        VkGraphicsPipelineCreateInfo pc{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO}; pc.pNext=&rendering; pc.stageCount=2; pc.pStages=stages;
        pc.pVertexInputState=&vertex; pc.pInputAssemblyState=&assembly; pc.pViewportState=&vp; pc.pRasterizationState=&rs;
        pc.pMultisampleState=&ms; pc.pDepthStencilState=&ds; pc.pColorBlendState=&blend; pc.pDynamicState=&dyn; pc.layout=graphicsLayout;
        auto result=vkCreateGraphicsPipelines(gpu.device,VK_NULL_HANDLE,1,&pc,nullptr,&graphics);
        vkDestroyShaderModule(gpu.device,vs,nullptr); vkDestroyShaderModule(gpu.device,fs,nullptr); check(result,"graphics pipeline");
    }
};
static void error(JNIEnv* env,const std::exception& e){
    auto cls=env->FindClass("java/lang/IllegalStateException"); if(cls) env->ThrowNew(cls,e.what());
}
}
extern "C" JNIEXPORT jlong JNICALL Java_com_issisx_impactforge_Native_create(JNIEnv* env,jobject,jobject surface){
    try{auto s=std::make_unique<forge::Session>(); s->init(env,surface); return reinterpret_cast<jlong>(s.release());}
    catch(const std::exception& e){forge::error(env,e); return 0;}
}
extern "C" JNIEXPORT jfloat JNICALL Java_com_issisx_impactforge_Native_frame(JNIEnv* env,jobject,jlong handle,jint rev,jfloat angle,jfloat speed,jfloat ratio,jfloat core,jfloat spin,jint seed,jboolean run,jfloat yaw,jfloat pitch,jfloat zoom,jint view,jboolean bare,jint width,jint height){
    try{
        auto& s=*reinterpret_cast<forge::Session*>(handle);
        s.setSetup(rev,{angle,speed,ratio,core,spin,uint32_t(seed)});
        return s.frame(run,yaw,pitch,zoom,view,bare,width,height);
    }catch(const std::exception& e){forge::error(env,e); return -1;}
}
extern "C" JNIEXPORT void JNICALL Java_com_issisx_impactforge_Native_destroy(JNIEnv*,jobject,jlong handle){delete reinterpret_cast<forge::Session*>(handle);}
