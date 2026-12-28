#pragma once
#include <vulkan/vulkan.h>
#ifdef __ANDROID__
#include <android/native_window.h>
#endif
#include "particle.hpp"
#include <atomic>
#include <string>
#include <vector>
#include <stdexcept>

namespace forge {
inline void check(VkResult result,const char* what) {
    if(result!=VK_SUCCESS) throw std::runtime_error(std::string(what)+": Vulkan "+std::to_string(result));
}
struct Buffer {
    VkBuffer handle{};
    VkDeviceMemory memory{};
    void* mapped{};
};
class Gpu {
public:
    Gpu()=default;
    Gpu(const Gpu&)=delete;
    Gpu& operator=(const Gpu&)=delete;
    ~Gpu();
    void init(uint32_t count, const std::string& validation=""
#ifdef __ANDROID__
        ,ANativeWindow* window=nullptr
#endif
    );
    void reset(const Setup& s);
    void step(float dt);
    void encodeStep(float dt);
    const Particle* particles() const { return static_cast<const Particle*>(storage[0].mapped); }
    const V4* density() const { return static_cast<const V4*>(storage[1].mapped); }
    const V4* forces() const { return static_cast<const V4*>(storage[2].mapped); }
    void poisonOutputs();
    uint32_t size() const { return count; }
    float time() const { return elapsed; }
    unsigned errors() const { return validationErrors.load(); }
    void begin();
    void submit();
    void barrier(VkPipelineStageFlags src,VkAccessFlags srcAccess,VkPipelineStageFlags dst,VkAccessFlags dstAccess);
    uint32_t memoryType(uint32_t bits,VkMemoryPropertyFlags flags) const;
    VkShaderModule shader(const uint32_t* words,size_t size) const;

    VkInstance instance{};
    VkPhysicalDevice physical{};
    VkDevice device{};
    VkQueue queue{};
    uint32_t queueFamily{};
    VkCommandPool pool{};
    VkCommandBuffer command{};
    VkDescriptorSetLayout layout{};
    VkDescriptorSet descriptors{};
#ifdef __ANDROID__
    VkSurfaceKHR surface{};
#endif
private:
    void createBuffer(Buffer& b,VkDeviceSize size);
    void dispatch(uint32_t mode,float dt);
    uint32_t count{};
    float elapsed{};
    std::atomic<unsigned> validationErrors{};
    VkDebugUtilsMessengerEXT debug{};
    VkDescriptorPool descriptorPool{};
    VkPipelineLayout computeLayout{};
    VkPipeline compute{};
    std::array<Buffer,3> storage{};
    static VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(VkDebugUtilsMessageSeverityFlagBitsEXT,VkDebugUtilsMessageTypeFlagsEXT,const VkDebugUtilsMessengerCallbackDataEXT*,void*);
};
}
