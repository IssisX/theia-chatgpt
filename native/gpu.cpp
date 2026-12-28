#include "gpu.hpp"
#include "solver_comp.hpp"
#include <cstring>
#include <cstdio>
#include <limits>

namespace forge {
VKAPI_ATTR VkBool32 VKAPI_CALL Gpu::debugCallback(VkDebugUtilsMessageSeverityFlagBitsEXT severity,VkDebugUtilsMessageTypeFlagsEXT,const VkDebugUtilsMessengerCallbackDataEXT* msg,void* data){
    if(severity&VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) static_cast<Gpu*>(data)->validationErrors++;
    std::fprintf(stderr,"Vulkan validation: %s\n",msg->pMessage);
    return VK_FALSE;
}
void Gpu::init(uint32_t n,const std::string& validation
#ifdef __ANDROID__
    ,ANativeWindow* window
#endif
){
    if(n<2) throw std::runtime_error("At least two particles required");
    count=n;
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName="Impact Forge"; app.apiVersion=VK_API_VERSION_1_3;
    std::vector<const char*> extensions;
#ifdef __ANDROID__
    if(!window) throw std::runtime_error("Missing Android surface");
    extensions={VK_KHR_SURFACE_EXTENSION_NAME,VK_KHR_ANDROID_SURFACE_EXTENSION_NAME};
#endif
    const char* layer="VK_LAYER_KHRONOS_validation";
    VkValidationFeatureEnableEXT feature=validation=="gpu"?VK_VALIDATION_FEATURE_ENABLE_GPU_ASSISTED_EXT:VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT;
    VkValidationFeaturesEXT vf{VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT};
    vf.enabledValidationFeatureCount=1; vf.pEnabledValidationFeatures=&feature;
    VkDebugUtilsMessengerCreateInfoEXT messenger{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
    messenger.messageSeverity=VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT|VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    messenger.messageType=VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT|VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT|VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    messenger.pfnUserCallback=debugCallback; messenger.pUserData=this;
    VkInstanceCreateInfo ic{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO}; ic.pApplicationInfo=&app;
    if(!validation.empty()){
        extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        extensions.push_back(VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME);
        ic.enabledLayerCount=1; ic.ppEnabledLayerNames=&layer;
        vf.pNext=&messenger; ic.pNext=&vf;
    }
    ic.enabledExtensionCount=uint32_t(extensions.size()); ic.ppEnabledExtensionNames=extensions.data();
    check(vkCreateInstance(&ic,nullptr,&instance),"create instance");
    if(!validation.empty()){
        auto create=reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(vkGetInstanceProcAddr(instance,"vkCreateDebugUtilsMessengerEXT"));
        if(!create) throw std::runtime_error("Debug messenger not available");
        check(create(instance,&messenger,nullptr,&debug),"create debug messenger");
    }
#ifdef __ANDROID__
    VkAndroidSurfaceCreateInfoKHR sc{VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR}; sc.window=window;
    check(vkCreateAndroidSurfaceKHR(instance,&sc,nullptr,&surface),"create Android surface");
#endif
    uint32_t num=0; check(vkEnumeratePhysicalDevices(instance,&num,nullptr),"enumerate devices");
    std::vector<VkPhysicalDevice> devices(num);
    check(vkEnumeratePhysicalDevices(instance,&num,devices.data()),"enumerate device list");
    for(auto p:devices){
        VkPhysicalDeviceProperties props{}; vkGetPhysicalDeviceProperties(p,&props);
        if(props.apiVersion<VK_API_VERSION_1_3) continue;
        uint32_t nfamilies=0; vkGetPhysicalDeviceQueueFamilyProperties(p,&nfamilies,nullptr);
        std::vector<VkQueueFamilyProperties> families(nfamilies);
        vkGetPhysicalDeviceQueueFamilyProperties(p,&nfamilies,families.data());
        for(uint32_t f=0;f<nfamilies;++f){
            if(!(families[f].queueFlags&VK_QUEUE_COMPUTE_BIT)||!(families[f].queueFlags&VK_QUEUE_GRAPHICS_BIT)) continue;
#ifdef __ANDROID__
            VkBool32 present=VK_FALSE; check(vkGetPhysicalDeviceSurfaceSupportKHR(p,f,surface,&present),"surface support");
            if(!present) continue;
#endif
            physical=p; queueFamily=f; break;
        }
        if(physical) break;
    }
    if(!physical) throw std::runtime_error("No Vulkan 1.3 compute device with required queue");
    float priority=1.f; VkDeviceQueueCreateInfo qc{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qc.queueFamilyIndex=queueFamily; qc.queueCount=1; qc.pQueuePriorities=&priority;
    VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO}; dc.queueCreateInfoCount=1; dc.pQueueCreateInfos=&qc;
    // glslc Vulkan 1.3 uses LocalSizeId, which requires maintenance4.
    VkPhysicalDeviceVulkan13Features supported{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    VkPhysicalDeviceFeatures2 all{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2}; all.pNext=&supported;
    vkGetPhysicalDeviceFeatures2(physical,&all);
    VkPhysicalDeviceVulkan13Features enabled{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    if(!supported.maintenance4) throw std::runtime_error("Vulkan maintenance4 unavailable");
    enabled.maintenance4=VK_TRUE;
    if(!supported.dynamicRendering) throw std::runtime_error("Dynamic rendering unavailable");
    enabled.dynamicRendering=VK_TRUE;
#ifdef __ANDROID__
    const char* swap=VK_KHR_SWAPCHAIN_EXTENSION_NAME; dc.enabledExtensionCount=1; dc.ppEnabledExtensionNames=&swap;
#endif
    dc.pNext=&enabled;
    check(vkCreateDevice(physical,&dc,nullptr,&device),"create device");
    vkGetDeviceQueue(device,queueFamily,0,&queue);
    VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; pc.queueFamilyIndex=queueFamily; pc.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    check(vkCreateCommandPool(device,&pc,nullptr,&pool),"create command pool");
    VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ca.commandPool=pool; ca.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY; ca.commandBufferCount=1;
    check(vkAllocateCommandBuffers(device,&ca,&command),"allocate command buffer");
    createBuffer(storage[0],sizeof(Particle)*count);
    createBuffer(storage[1],sizeof(V4)*count); createBuffer(storage[2],sizeof(V4)*count*2);
    VkDescriptorSetLayoutBinding bindings[3]{};
    for(uint32_t i=0;i<3;++i){
        bindings[i].binding=i; bindings[i].descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; bindings[i].descriptorCount=1;
        bindings[i].stageFlags=VK_SHADER_STAGE_COMPUTE_BIT;
        if(i<2) bindings[i].stageFlags|=VK_SHADER_STAGE_VERTEX_BIT;
    }
    VkDescriptorSetLayoutCreateInfo lc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO}; lc.bindingCount=3; lc.pBindings=bindings;
    check(vkCreateDescriptorSetLayout(device,&lc,nullptr,&layout),"create descriptor layout");
    VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,3};
    VkDescriptorPoolCreateInfo dpc{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO}; dpc.maxSets=1; dpc.poolSizeCount=1; dpc.pPoolSizes=&ps;
    check(vkCreateDescriptorPool(device,&dpc,nullptr,&descriptorPool),"create descriptor pool");
    VkDescriptorSetAllocateInfo da{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    da.descriptorPool=descriptorPool; da.descriptorSetCount=1; da.pSetLayouts=&layout;
    check(vkAllocateDescriptorSets(device,&da,&descriptors),"allocate descriptors");
    VkDescriptorBufferInfo infos[3]{}; VkWriteDescriptorSet writes[3]{};
    for(uint32_t i=0;i<3;++i){
        infos[i]={storage[i].handle,0,VK_WHOLE_SIZE};
        writes[i]={VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; writes[i].dstSet=descriptors;
        writes[i].dstBinding=i; writes[i].descriptorCount=1; writes[i].descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; writes[i].pBufferInfo=&infos[i];
    }
    vkUpdateDescriptorSets(device,3,writes,0,nullptr);
    VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(Push)};
    VkPipelineLayoutCreateInfo plc{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    plc.setLayoutCount=1; plc.pSetLayouts=&layout; plc.pushConstantRangeCount=1; plc.pPushConstantRanges=&range;
    check(vkCreatePipelineLayout(device,&plc,nullptr,&computeLayout),"create compute layout");
    auto module=shader(solver_comp,sizeof(solver_comp));
    VkComputePipelineCreateInfo cp{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO}; cp.layout=computeLayout;
    cp.stage={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}; cp.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT; cp.stage.module=module; cp.stage.pName="main";
    VkResult result=vkCreateComputePipelines(device,VK_NULL_HANDLE,1,&cp,nullptr,&compute);
    vkDestroyShaderModule(device,module,nullptr); check(result,"create compute pipeline");
    reset(Setup{});
}
uint32_t Gpu::memoryType(uint32_t bits,VkMemoryPropertyFlags flags) const {
    VkPhysicalDeviceMemoryProperties p{}; vkGetPhysicalDeviceMemoryProperties(physical,&p);
    for(uint32_t i=0;i<p.memoryTypeCount;++i) if((bits&(1u<<i))&&(p.memoryTypes[i].propertyFlags&flags)==flags) return i;
    throw std::runtime_error("No compatible Vulkan memory");
}
void Gpu::createBuffer(Buffer& b,VkDeviceSize bytes){
    VkBufferCreateInfo bc{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO}; bc.size=bytes; bc.usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT; bc.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
    check(vkCreateBuffer(device,&bc,nullptr,&b.handle),"create storage");
    VkMemoryRequirements req{}; vkGetBufferMemoryRequirements(device,b.handle,&req);
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO}; alloc.allocationSize=req.size;
    alloc.memoryTypeIndex=memoryType(req.memoryTypeBits,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    check(vkAllocateMemory(device,&alloc,nullptr,&b.memory),"allocate storage");
    check(vkBindBufferMemory(device,b.handle,b.memory,0),"bind storage");
    check(vkMapMemory(device,b.memory,0,VK_WHOLE_SIZE,0,&b.mapped),"map storage");
}
VkShaderModule Gpu::shader(const uint32_t* words,size_t bytes) const {
    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO}; ci.codeSize=bytes; ci.pCode=words;
    VkShaderModule m{}; check(vkCreateShaderModule(device,&ci,nullptr,&m),"shader module"); return m;
}
void Gpu::reset(const Setup& s){
    check(vkQueueWaitIdle(queue),"wait before reset");
    auto p=makeInitial(count,s); std::memcpy(storage[0].mapped,p.data(),p.size()*sizeof(Particle));
    std::memset(storage[1].mapped,0,count*sizeof(V4)); std::memset(storage[2].mapped,0,count*sizeof(V4)*2); elapsed=0;
    begin();
    barrier(VK_PIPELINE_STAGE_HOST_BIT,VK_ACCESS_HOST_WRITE_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT);
    dispatch(0,0); dispatch(1,0); submit();
}
void Gpu::poisonOutputs(){
    check(vkQueueWaitIdle(queue),"wait before poison");
    const float nan=std::numeric_limits<float>::quiet_NaN();
    for(int b=1;b<=2;++b) std::fill_n(static_cast<V4*>(storage[b].mapped),count*(b==2?2:1),V4{nan,nan,nan,nan});
}
void Gpu::begin(){
    check(vkResetCommandBuffer(command,0),"reset command buffer");
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; bi.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    check(vkBeginCommandBuffer(command,&bi),"begin commands");
}
void Gpu::barrier(VkPipelineStageFlags src,VkAccessFlags sa,VkPipelineStageFlags dst,VkAccessFlags da){
    VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER}; b.srcAccessMask=sa; b.dstAccessMask=da;
    vkCmdPipelineBarrier(command,src,dst,0,1,&b,0,nullptr,0,nullptr);
}
void Gpu::dispatch(uint32_t mode,float dt){
    Push p{}; p.n=count; p.mode=mode; p.dt=dt; p.time=elapsed;
    vkCmdBindPipeline(command,VK_PIPELINE_BIND_POINT_COMPUTE,compute);
    vkCmdBindDescriptorSets(command,VK_PIPELINE_BIND_POINT_COMPUTE,computeLayout,0,1,&descriptors,0,nullptr);
    vkCmdPushConstants(command,computeLayout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(p),&p);
    vkCmdDispatch(command,(count+63)/64,1,1);
    barrier(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT);
}
void Gpu::encodeStep(float dt){
    barrier(VK_PIPELINE_STAGE_HOST_BIT|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_HOST_WRITE_BIT|VK_ACCESS_SHADER_WRITE_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT);
    dispatch(0,dt); dispatch(1,dt); dispatch(2,dt);
    dispatch(0,dt); dispatch(1,dt); dispatch(3,dt);
    elapsed+=dt;
}
void Gpu::submit(){
    barrier(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_SHADER_WRITE_BIT,VK_PIPELINE_STAGE_HOST_BIT,VK_ACCESS_HOST_READ_BIT);
    check(vkEndCommandBuffer(command),"end commands");
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO}; si.commandBufferCount=1; si.pCommandBuffers=&command;
    check(vkQueueSubmit(queue,1,&si,VK_NULL_HANDLE),"submit compute"); check(vkQueueWaitIdle(queue),"wait for compute");
}
void Gpu::step(float dt){ begin(); encodeStep(dt); submit(); }
Gpu::~Gpu(){
    if(device){
        vkDeviceWaitIdle(device);
        if(compute) vkDestroyPipeline(device,compute,nullptr);
        if(computeLayout) vkDestroyPipelineLayout(device,computeLayout,nullptr);
        if(descriptorPool) vkDestroyDescriptorPool(device,descriptorPool,nullptr);
        if(layout) vkDestroyDescriptorSetLayout(device,layout,nullptr);
        for(auto& b:storage){
            if(b.mapped) vkUnmapMemory(device,b.memory);
            if(b.handle) vkDestroyBuffer(device,b.handle,nullptr);
            if(b.memory) vkFreeMemory(device,b.memory,nullptr);
        }
        if(pool) vkDestroyCommandPool(device,pool,nullptr);
        vkDestroyDevice(device,nullptr);
    }
#ifdef __ANDROID__
    if(surface) vkDestroySurfaceKHR(instance,surface,nullptr);
#endif
    if(debug){
        auto destroy=reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(vkGetInstanceProcAddr(instance,"vkDestroyDebugUtilsMessengerEXT"));
        if(destroy) destroy(instance,debug,nullptr);
    }
    if(instance) vkDestroyInstance(instance,nullptr);
}
}
