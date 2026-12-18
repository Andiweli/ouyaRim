#pragma once
// Self-contained minimal Vulkan 1.1 C ABI definitions + cross-platform dynamic loader.
// Requires ZERO build-time Vulkan SDK / headers / link libraries on macOS, Windows, and Linux.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  undef near
#  undef far
#  if !defined(_WIN64)
#    define OSK_VKAPI __stdcall
#  else
#    define OSK_VKAPI
#  endif
#else
#  include <dlfcn.h>
#  if defined(__APPLE__)
#    include <mach-o/dyld.h>
#  endif
#  define OSK_VKAPI
#endif

namespace pvs_vk {

using VkBool32 = uint32_t;
using VkFlags = uint32_t;
using VkDeviceSize = uint64_t;
using VkResult = int32_t;
using VkStructureType = int32_t;

static constexpr VkResult VK_SUCCESS = 0;
static constexpr VkBool32 VK_FALSE = 0;
static constexpr VkBool32 VK_TRUE = 1;
static constexpr VkDeviceSize VK_WHOLE_SIZE = ~0ull;
static constexpr uint32_t VK_QUEUE_FAMILY_IGNORED = ~0u;
static constexpr uint32_t VK_API_VERSION_1_1 = (1u << 22) | (1u << 12);
static constexpr uint32_t VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR = 0x00000001u;

// Dispatchable handles (pointers on all architectures)
struct VkInstance_T;       using VkInstance = VkInstance_T *;
struct VkPhysicalDevice_T; using VkPhysicalDevice = VkPhysicalDevice_T *;
struct VkDevice_T;         using VkDevice = VkDevice_T *;
struct VkQueue_T;          using VkQueue = VkQueue_T *;
struct VkCommandBuffer_T;  using VkCommandBuffer = VkCommandBuffer_T *;

// Non-dispatchable handles (64-bit on all architectures per Vulkan spec)
using VkSemaphore = uint64_t;
using VkFence = uint64_t;
using VkDeviceMemory = uint64_t;
using VkBuffer = uint64_t;
using VkImage = uint64_t;
using VkBufferView = uint64_t;
using VkImageView = uint64_t;
using VkShaderModule = uint64_t;
using VkPipelineCache = uint64_t;
using VkPipelineLayout = uint64_t;
using VkRenderPass = uint64_t;
using VkPipeline = uint64_t;
using VkDescriptorSetLayout = uint64_t;
using VkSampler = uint64_t;
using VkDescriptorPool = uint64_t;
using VkDescriptorSet = uint64_t;
using VkFramebuffer = uint64_t;
using VkCommandPool = uint64_t;

// Structure types
static constexpr VkStructureType VK_STRUCTURE_TYPE_APPLICATION_INFO = 0;
static constexpr VkStructureType VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO = 1;
static constexpr VkStructureType VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO = 2;
static constexpr VkStructureType VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO = 3;
static constexpr VkStructureType VK_STRUCTURE_TYPE_SUBMIT_INFO = 4;
static constexpr VkStructureType VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO = 5;
static constexpr VkStructureType VK_STRUCTURE_TYPE_FENCE_CREATE_INFO = 8;
static constexpr VkStructureType VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO = 12;
static constexpr VkStructureType VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO = 14;
static constexpr VkStructureType VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO = 15;
static constexpr VkStructureType VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO = 16;
static constexpr VkStructureType VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO = 18;
static constexpr VkStructureType VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO = 19;
static constexpr VkStructureType VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO = 20;
static constexpr VkStructureType VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO = 22;
static constexpr VkStructureType VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO = 23;
static constexpr VkStructureType VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO = 24;
static constexpr VkStructureType VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO = 25;
static constexpr VkStructureType VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO = 27;
static constexpr VkStructureType VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO = 28;
static constexpr VkStructureType VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO = 29;
static constexpr VkStructureType VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO = 30;
static constexpr VkStructureType VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO = 31;
static constexpr VkStructureType VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO = 32;
static constexpr VkStructureType VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO = 33;
static constexpr VkStructureType VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO = 34;
static constexpr VkStructureType VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET = 35;
static constexpr VkStructureType VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO = 37;
static constexpr VkStructureType VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO = 38;
static constexpr VkStructureType VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO = 39;
static constexpr VkStructureType VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO = 40;
static constexpr VkStructureType VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO = 42;
static constexpr VkStructureType VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO = 43;
static constexpr VkStructureType VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER = 45;
static constexpr VkStructureType VK_STRUCTURE_TYPE_MEMORY_BARRIER = 46;

// Enums & bitflags
static constexpr int32_t VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU = 1;
static constexpr int32_t VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU = 2;
static constexpr int32_t VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU = 3;
static constexpr int32_t VK_PHYSICAL_DEVICE_TYPE_CPU = 4;

static constexpr VkFlags VK_QUEUE_GRAPHICS_BIT = 0x00000001u;
static constexpr VkFlags VK_QUEUE_COMPUTE_BIT = 0x00000002u;

static constexpr VkFlags VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT = 0x00000001u;
static constexpr VkFlags VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT = 0x00000002u;
static constexpr VkFlags VK_MEMORY_PROPERTY_HOST_COHERENT_BIT = 0x00000004u;
static constexpr VkFlags VK_MEMORY_PROPERTY_HOST_CACHED_BIT = 0x00000008u;
static constexpr VkFlags VK_MEMORY_HEAP_DEVICE_LOCAL_BIT = 0x00000001u;

static constexpr VkFlags VK_BUFFER_USAGE_TRANSFER_SRC_BIT = 0x00000001u;
static constexpr VkFlags VK_BUFFER_USAGE_TRANSFER_DST_BIT = 0x00000002u;
static constexpr VkFlags VK_BUFFER_USAGE_STORAGE_BUFFER_BIT = 0x00000020u;
static constexpr VkFlags VK_BUFFER_USAGE_INDEX_BUFFER_BIT = 0x00000040u;
static constexpr VkFlags VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT = 0x00000100u;

static constexpr VkFlags VK_IMAGE_USAGE_SAMPLED_BIT = 0x00000004u;
static constexpr VkFlags VK_IMAGE_USAGE_STORAGE_BIT = 0x00000008u;
static constexpr VkFlags VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT = 0x00000020u;
static constexpr VkFlags VK_IMAGE_ASPECT_COLOR_BIT = 0x00000001u;
static constexpr VkFlags VK_IMAGE_ASPECT_DEPTH_BIT = 0x00000002u;

static constexpr int32_t VK_FORMAT_R32_SFLOAT = 100;
static constexpr int32_t VK_FORMAT_D32_SFLOAT = 126;
static constexpr int32_t VK_IMAGE_TYPE_2D = 1;
static constexpr int32_t VK_IMAGE_VIEW_TYPE_2D = 1;
static constexpr int32_t VK_IMAGE_TILING_OPTIMAL = 0;
static constexpr int32_t VK_SHARING_MODE_EXCLUSIVE = 0;
static constexpr int32_t VK_SAMPLE_COUNT_1_BIT = 1;
static constexpr int32_t VK_IMAGE_LAYOUT_UNDEFINED = 0;
static constexpr int32_t VK_IMAGE_LAYOUT_GENERAL = 1;
static constexpr int32_t VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL = 3;
static constexpr int32_t VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL = 5;

static constexpr int32_t VK_FILTER_NEAREST = 0;
static constexpr int32_t VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE = 2;

static constexpr int32_t VK_ATTACHMENT_LOAD_OP_LOAD = 0;
static constexpr int32_t VK_ATTACHMENT_LOAD_OP_CLEAR = 1;
static constexpr int32_t VK_ATTACHMENT_LOAD_OP_DONT_CARE = 2;
static constexpr int32_t VK_ATTACHMENT_STORE_OP_STORE = 0;
static constexpr int32_t VK_ATTACHMENT_STORE_OP_DONT_CARE = 1;

static constexpr int32_t VK_PIPELINE_BIND_POINT_GRAPHICS = 0;
static constexpr int32_t VK_PIPELINE_BIND_POINT_COMPUTE = 1;
static constexpr int32_t VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER = 1;
static constexpr int32_t VK_DESCRIPTOR_TYPE_STORAGE_IMAGE = 3;
static constexpr int32_t VK_DESCRIPTOR_TYPE_STORAGE_BUFFER = 7;

static constexpr VkFlags VK_SHADER_STAGE_VERTEX_BIT = 0x00000001u;
static constexpr VkFlags VK_SHADER_STAGE_FRAGMENT_BIT = 0x00000010u;
static constexpr VkFlags VK_SHADER_STAGE_COMPUTE_BIT = 0x00000020u;

static constexpr int32_t VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST = 3;
static constexpr int32_t VK_POLYGON_MODE_FILL = 0;
static constexpr VkFlags VK_CULL_MODE_NONE = 0u;
static constexpr VkFlags VK_CULL_MODE_BACK_BIT = 0x00000002u;
static constexpr int32_t VK_FRONT_FACE_COUNTER_CLOCKWISE = 0;
static constexpr int32_t VK_COMPARE_OP_GREATER = 4;
static constexpr int32_t VK_COMPARE_OP_GREATER_OR_EQUAL = 6;
static constexpr int32_t VK_DYNAMIC_STATE_VIEWPORT = 0;
static constexpr int32_t VK_DYNAMIC_STATE_SCISSOR = 1;
static constexpr int32_t VK_SUBPASS_CONTENTS_INLINE = 0;
static constexpr int32_t VK_INDEX_TYPE_UINT32 = 1;

static constexpr VkFlags VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT = 0x00000002u;
static constexpr int32_t VK_COMMAND_BUFFER_LEVEL_PRIMARY = 0;
static constexpr VkFlags VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT = 0x00000001u;
static constexpr VkFlags VK_FENCE_CREATE_SIGNALED_BIT = 0x00000001u;

static constexpr VkFlags VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT = 0x00000001u;
static constexpr VkFlags VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT = 0x00000002u;
static constexpr VkFlags VK_PIPELINE_STAGE_VERTEX_INPUT_BIT = 0x00000004u;
static constexpr VkFlags VK_PIPELINE_STAGE_VERTEX_SHADER_BIT = 0x00000008u;
static constexpr VkFlags VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT = 0x00000080u;
static constexpr VkFlags VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT = 0x00000100u;
static constexpr VkFlags VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT = 0x00000200u;
static constexpr VkFlags VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT = 0x00000800u;
static constexpr VkFlags VK_PIPELINE_STAGE_TRANSFER_BIT = 0x00001000u;
static constexpr VkFlags VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT = 0x00008000u;

static constexpr VkFlags VK_ACCESS_INDIRECT_COMMAND_READ_BIT = 0x00000001u;
static constexpr VkFlags VK_ACCESS_INDEX_READ_BIT = 0x00000002u;
static constexpr VkFlags VK_ACCESS_SHADER_READ_BIT = 0x00000020u;
static constexpr VkFlags VK_ACCESS_SHADER_WRITE_BIT = 0x00000040u;
static constexpr VkFlags VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT = 0x00000200u;
static constexpr VkFlags VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT = 0x00000400u;
static constexpr VkFlags VK_ACCESS_TRANSFER_WRITE_BIT = 0x00001000u;
static constexpr VkFlags VK_ACCESS_MEMORY_READ_BIT = 0x00008000u;

// Structs (exact Vulkan 1.0/1.1 C ABI layouts)
struct VkOffset2D { int32_t x, y; };
struct VkExtent2D { uint32_t width, height; };
struct VkExtent3D { uint32_t width, height, depth; };
struct VkRect2D { VkOffset2D offset; VkExtent2D extent; };
struct VkViewport { float x, y, width, height, minDepth, maxDepth; };

struct VkApplicationInfo {
    VkStructureType sType; const void *pNext;
    const char *pApplicationName; uint32_t applicationVersion;
    const char *pEngineName; uint32_t engineVersion;
    uint32_t apiVersion;
};
struct VkInstanceCreateInfo {
    VkStructureType sType; const void *pNext; VkFlags flags;
    const VkApplicationInfo *pApplicationInfo;
    uint32_t enabledLayerCount; const char *const *ppEnabledLayerNames;
    uint32_t enabledExtensionCount; const char *const *ppEnabledExtensionNames;
};
struct VkExtensionProperties { char extensionName[256]; uint32_t specVersion; };
struct VkPhysicalDeviceFeatures {
    VkBool32 pad_before[26]; // robustBufferAccess .. vertexPipelineStoresAndAtomics (26 * 4 = 104 bytes)
    VkBool32 fragmentStoresAndAtomics; // offset 104
    VkBool32 pad_after[28];  // total 55 * 4 = 220 bytes
};
struct alignas(8) VkPhysicalDeviceLimits {
    uint32_t maxImageDimension1D;      // 0
    uint32_t maxImageDimension2D;      // 4
    uint32_t pad0[5];                  // 8..27
    uint32_t maxStorageBufferRange;    // 28
    uint32_t pad1[47];                 // 32..219
    uint32_t maxComputeWorkGroupCount[3]; // 220..231
    uint8_t  pad2[504 - 232];          // total 504 bytes
};
struct VkPhysicalDeviceSparseProperties { VkBool32 v[5]; };
struct VkPhysicalDeviceProperties {
    uint32_t apiVersion, driverVersion, vendorID, deviceID;
    int32_t deviceType;
    char deviceName[256];
    uint8_t pipelineCacheUUID[16];
    VkPhysicalDeviceLimits limits;
    VkPhysicalDeviceSparseProperties sparseProperties;
};
struct VkQueueFamilyProperties {
    VkFlags queueFlags; uint32_t queueCount; uint32_t timestampValidBits; VkExtent3D minImageTransferGranularity;
};
struct VkMemoryType { VkFlags propertyFlags; uint32_t heapIndex; };
struct VkMemoryHeap { VkDeviceSize size; VkFlags flags; };
struct VkPhysicalDeviceMemoryProperties {
    uint32_t memoryTypeCount; VkMemoryType memoryTypes[32];
    uint32_t memoryHeapCount; VkMemoryHeap memoryHeaps[16];
};
struct VkDeviceQueueCreateInfo {
    VkStructureType sType; const void *pNext; VkFlags flags;
    uint32_t queueFamilyIndex; uint32_t queueCount; const float *pQueuePriorities;
};
struct VkDeviceCreateInfo {
    VkStructureType sType; const void *pNext; VkFlags flags;
    uint32_t queueCreateInfoCount; const VkDeviceQueueCreateInfo *pQueueCreateInfos;
    uint32_t enabledLayerCount; const char *const *ppEnabledLayerNames;
    uint32_t enabledExtensionCount; const char *const *ppEnabledExtensionNames;
    const VkPhysicalDeviceFeatures *pEnabledFeatures;
};
struct VkSubmitInfo {
    VkStructureType sType; const void *pNext;
    uint32_t waitSemaphoreCount; const VkSemaphore *pWaitSemaphores; const VkFlags *pWaitDstStageMask;
    uint32_t commandBufferCount; const VkCommandBuffer *pCommandBuffers;
    uint32_t signalSemaphoreCount; const VkSemaphore *pSignalSemaphores;
};
struct VkMemoryRequirements { VkDeviceSize size, alignment; uint32_t memoryTypeBits; };
struct VkMemoryAllocateInfo { VkStructureType sType; const void *pNext; VkDeviceSize allocationSize; uint32_t memoryTypeIndex; };
struct VkFenceCreateInfo { VkStructureType sType; const void *pNext; VkFlags flags; };
struct VkBufferCreateInfo {
    VkStructureType sType; const void *pNext; VkFlags flags;
    VkDeviceSize size; VkFlags usage; int32_t sharingMode;
    uint32_t queueFamilyIndexCount; const uint32_t *pQueueFamilyIndices;
};
struct VkBufferCopy { VkDeviceSize srcOffset, dstOffset, size; };
struct VkImageCreateInfo {
    VkStructureType sType; const void *pNext; VkFlags flags;
    int32_t imageType; int32_t format; VkExtent3D extent;
    uint32_t mipLevels, arrayLayers; int32_t samples, tiling;
    VkFlags usage; int32_t sharingMode;
    uint32_t queueFamilyIndexCount; const uint32_t *pQueueFamilyIndices;
    int32_t initialLayout;
};
struct VkComponentMapping { int32_t r, g, b, a; };
struct VkImageSubresourceRange { VkFlags aspectMask; uint32_t baseMipLevel, levelCount, baseArrayLayer, layerCount; };
struct VkImageViewCreateInfo {
    VkStructureType sType; const void *pNext; VkFlags flags;
    VkImage image; int32_t viewType, format;
    VkComponentMapping components; VkImageSubresourceRange subresourceRange;
};
struct VkSamplerCreateInfo {
    VkStructureType sType; const void *pNext; VkFlags flags;
    int32_t magFilter, minFilter, mipmapMode, addressModeU, addressModeV, addressModeW;
    float mipLodBias; VkBool32 anisotropyEnable; float maxAnisotropy;
    VkBool32 compareEnable; int32_t compareOp; float minLod, maxLod;
    int32_t borderColor; VkBool32 unnormalizedCoordinates;
};
struct VkShaderModuleCreateInfo { VkStructureType sType; const void *pNext; VkFlags flags; size_t codeSize; const uint32_t *pCode; };
struct VkDescriptorSetLayoutBinding { uint32_t binding; int32_t descriptorType; uint32_t descriptorCount; VkFlags stageFlags; const VkSampler *pImmutableSamplers; };
struct VkDescriptorSetLayoutCreateInfo { VkStructureType sType; const void *pNext; VkFlags flags; uint32_t bindingCount; const VkDescriptorSetLayoutBinding *pBindings; };
struct VkDescriptorPoolSize { int32_t type; uint32_t descriptorCount; };
struct VkDescriptorPoolCreateInfo { VkStructureType sType; const void *pNext; VkFlags flags; uint32_t maxSets; uint32_t poolSizeCount; const VkDescriptorPoolSize *pPoolSizes; };
struct VkDescriptorSetAllocateInfo { VkStructureType sType; const void *pNext; VkDescriptorPool descriptorPool; uint32_t descriptorSetCount; const VkDescriptorSetLayout *pSetLayouts; };
struct VkDescriptorImageInfo { VkSampler sampler; VkImageView imageView; int32_t imageLayout; };
struct VkDescriptorBufferInfo { VkBuffer buffer; VkDeviceSize offset, range; };
struct VkWriteDescriptorSet {
    VkStructureType sType; const void *pNext; VkDescriptorSet dstSet;
    uint32_t dstBinding, dstArrayElement, descriptorCount; int32_t descriptorType;
    const VkDescriptorImageInfo *pImageInfo; const VkDescriptorBufferInfo *pBufferInfo; const VkBufferView *pTexelBufferView;
};
struct VkPushConstantRange { VkFlags stageFlags; uint32_t offset, size; };
struct VkPipelineLayoutCreateInfo {
    VkStructureType sType; const void *pNext; VkFlags flags;
    uint32_t setLayoutCount; const VkDescriptorSetLayout *pSetLayouts;
    uint32_t pushConstantRangeCount; const VkPushConstantRange *pPushConstantRanges;
};
struct VkPipelineShaderStageCreateInfo {
    VkStructureType sType; const void *pNext; VkFlags flags;
    VkFlags stage; VkShaderModule module; const char *pName; const void *pSpecializationInfo;
};
struct VkComputePipelineCreateInfo {
    VkStructureType sType; const void *pNext; VkFlags flags;
    VkPipelineShaderStageCreateInfo stage; VkPipelineLayout layout; VkPipeline basePipelineHandle; int32_t basePipelineIndex;
};
struct VkPipelineVertexInputStateCreateInfo {
    VkStructureType sType; const void *pNext; VkFlags flags;
    uint32_t vertexBindingDescriptionCount; const void *pVertexBindingDescriptions;
    uint32_t vertexAttributeDescriptionCount; const void *pVertexAttributeDescriptions;
};
struct VkPipelineInputAssemblyStateCreateInfo {
    VkStructureType sType; const void *pNext; VkFlags flags; int32_t topology; VkBool32 primitiveRestartEnable;
};
struct VkPipelineViewportStateCreateInfo {
    VkStructureType sType; const void *pNext; VkFlags flags;
    uint32_t viewportCount; const VkViewport *pViewports; uint32_t scissorCount; const VkRect2D *pScissors;
};
struct VkPipelineRasterizationStateCreateInfo {
    VkStructureType sType; const void *pNext; VkFlags flags;
    VkBool32 depthClampEnable, rasterizerDiscardEnable;
    int32_t polygonMode; VkFlags cullMode; int32_t frontFace;
    VkBool32 depthBiasEnable; float depthBiasConstantFactor, depthBiasClamp, depthBiasSlopeFactor, lineWidth;
};
struct VkPipelineMultisampleStateCreateInfo {
    VkStructureType sType; const void *pNext; VkFlags flags;
    int32_t rasterizationSamples; VkBool32 sampleShadingEnable; float minSampleShading;
    const uint32_t *pSampleMask; VkBool32 alphaToCoverageEnable, alphaToOneEnable;
};
struct VkStencilOpState { int32_t failOp, passOp, depthFailOp, compareOp; uint32_t compareMask, writeMask, reference; };
struct VkPipelineDepthStencilStateCreateInfo {
    VkStructureType sType; const void *pNext; VkFlags flags;
    VkBool32 depthTestEnable, depthWriteEnable; int32_t depthCompareOp;
    VkBool32 depthBoundsTestEnable, stencilTestEnable;
    VkStencilOpState front, back; float minDepthBounds, maxDepthBounds;
};
struct VkPipelineDynamicStateCreateInfo {
    VkStructureType sType; const void *pNext; VkFlags flags; uint32_t dynamicStateCount; const int32_t *pDynamicStates;
};
struct VkGraphicsPipelineCreateInfo {
    VkStructureType sType; const void *pNext; VkFlags flags;
    uint32_t stageCount; const VkPipelineShaderStageCreateInfo *pStages;
    const VkPipelineVertexInputStateCreateInfo *pVertexInputState;
    const VkPipelineInputAssemblyStateCreateInfo *pInputAssemblyState;
    const void *pTessellationState;
    const VkPipelineViewportStateCreateInfo *pViewportState;
    const VkPipelineRasterizationStateCreateInfo *pRasterizationState;
    const VkPipelineMultisampleStateCreateInfo *pMultisampleState;
    const VkPipelineDepthStencilStateCreateInfo *pDepthStencilState;
    const void *pColorBlendState;
    const VkPipelineDynamicStateCreateInfo *pDynamicState;
    VkPipelineLayout layout; VkRenderPass renderPass; uint32_t subpass;
    VkPipeline basePipelineHandle; int32_t basePipelineIndex;
};
struct VkAttachmentDescription {
    VkFlags flags; int32_t format, samples, loadOp, storeOp, stencilLoadOp, stencilStoreOp, initialLayout, finalLayout;
};
struct VkAttachmentReference { uint32_t attachment; int32_t layout; };
struct VkSubpassDescription {
    VkFlags flags; int32_t pipelineBindPoint;
    uint32_t inputAttachmentCount; const VkAttachmentReference *pInputAttachments;
    uint32_t colorAttachmentCount; const VkAttachmentReference *pColorAttachments;
    const VkAttachmentReference *pResolveAttachments;
    const VkAttachmentReference *pDepthStencilAttachment;
    uint32_t preserveAttachmentCount; const uint32_t *pPreserveAttachments;
};
struct VkRenderPassCreateInfo {
    VkStructureType sType; const void *pNext; VkFlags flags;
    uint32_t attachmentCount; const VkAttachmentDescription *pAttachments;
    uint32_t subpassCount; const VkSubpassDescription *pSubpasses;
    uint32_t dependencyCount; const void *pDependencies;
};
struct VkFramebufferCreateInfo {
    VkStructureType sType; const void *pNext; VkFlags flags;
    VkRenderPass renderPass; uint32_t attachmentCount; const VkImageView *pAttachments;
    uint32_t width, height, layers;
};
struct VkCommandPoolCreateInfo { VkStructureType sType; const void *pNext; VkFlags flags; uint32_t queueFamilyIndex; };
struct VkCommandBufferAllocateInfo { VkStructureType sType; const void *pNext; VkCommandPool commandPool; int32_t level; uint32_t commandBufferCount; };
struct VkCommandBufferBeginInfo { VkStructureType sType; const void *pNext; VkFlags flags; const void *pInheritanceInfo; };
struct VkClearDepthStencilValue { float depth; uint32_t stencil; };
union VkClearValue { float color[4]; VkClearDepthStencilValue depthStencil; };
struct VkRenderPassBeginInfo {
    VkStructureType sType; const void *pNext; VkRenderPass renderPass; VkFramebuffer framebuffer;
    VkRect2D renderArea; uint32_t clearValueCount; const VkClearValue *pClearValues;
};
struct VkMemoryBarrier { VkStructureType sType; const void *pNext; VkFlags srcAccessMask, dstAccessMask; };
struct VkImageMemoryBarrier {
    VkStructureType sType; const void *pNext; VkFlags srcAccessMask, dstAccessMask;
    int32_t oldLayout, newLayout; uint32_t srcQueueFamilyIndex, dstQueueFamilyIndex;
    VkImage image; VkImageSubresourceRange subresourceRange;
};

// Function pointer typedefs
using PFN_vkVoidFunction = void (OSK_VKAPI *)(void);
using PFN_vkGetInstanceProcAddr = PFN_vkVoidFunction (OSK_VKAPI *)(VkInstance, const char *);
using PFN_vkGetDeviceProcAddr = PFN_vkVoidFunction (OSK_VKAPI *)(VkDevice, const char *);
using PFN_vkEnumerateInstanceExtensionProperties = VkResult (OSK_VKAPI *)(const char *, uint32_t *, VkExtensionProperties *);
using PFN_vkCreateInstance = VkResult (OSK_VKAPI *)(const VkInstanceCreateInfo *, const void *, VkInstance *);
using PFN_vkDestroyInstance = void (OSK_VKAPI *)(VkInstance, const void *);
using PFN_vkEnumeratePhysicalDevices = VkResult (OSK_VKAPI *)(VkInstance, uint32_t *, VkPhysicalDevice *);
using PFN_vkGetPhysicalDeviceProperties = void (OSK_VKAPI *)(VkPhysicalDevice, VkPhysicalDeviceProperties *);
using PFN_vkGetPhysicalDeviceFeatures = void (OSK_VKAPI *)(VkPhysicalDevice, VkPhysicalDeviceFeatures *);
using PFN_vkGetPhysicalDeviceQueueFamilyProperties = void (OSK_VKAPI *)(VkPhysicalDevice, uint32_t *, VkQueueFamilyProperties *);
using PFN_vkGetPhysicalDeviceMemoryProperties = void (OSK_VKAPI *)(VkPhysicalDevice, VkPhysicalDeviceMemoryProperties *);
using PFN_vkEnumerateDeviceExtensionProperties = VkResult (OSK_VKAPI *)(VkPhysicalDevice, const char *, uint32_t *, VkExtensionProperties *);
using PFN_vkCreateDevice = VkResult (OSK_VKAPI *)(VkPhysicalDevice, const VkDeviceCreateInfo *, const void *, VkDevice *);
using PFN_vkDestroyDevice = void (OSK_VKAPI *)(VkDevice, const void *);
using PFN_vkGetDeviceQueue = void (OSK_VKAPI *)(VkDevice, uint32_t, uint32_t, VkQueue *);
using PFN_vkCreateCommandPool = VkResult (OSK_VKAPI *)(VkDevice, const VkCommandPoolCreateInfo *, const void *, VkCommandPool *);
using PFN_vkDestroyCommandPool = void (OSK_VKAPI *)(VkDevice, VkCommandPool, const void *);
using PFN_vkResetCommandPool = VkResult (OSK_VKAPI *)(VkDevice, VkCommandPool, VkFlags);
using PFN_vkAllocateCommandBuffers = VkResult (OSK_VKAPI *)(VkDevice, const VkCommandBufferAllocateInfo *, VkCommandBuffer *);
using PFN_vkFreeCommandBuffers = void (OSK_VKAPI *)(VkDevice, VkCommandPool, uint32_t, const VkCommandBuffer *);
using PFN_vkBeginCommandBuffer = VkResult (OSK_VKAPI *)(VkCommandBuffer, const VkCommandBufferBeginInfo *);
using PFN_vkEndCommandBuffer = VkResult (OSK_VKAPI *)(VkCommandBuffer);
using PFN_vkQueueSubmit = VkResult (OSK_VKAPI *)(VkQueue, uint32_t, const VkSubmitInfo *, VkFence);
using PFN_vkQueueWaitIdle = VkResult (OSK_VKAPI *)(VkQueue);
using PFN_vkCreateFence = VkResult (OSK_VKAPI *)(VkDevice, const VkFenceCreateInfo *, const void *, VkFence *);
using PFN_vkDestroyFence = void (OSK_VKAPI *)(VkDevice, VkFence, const void *);
using PFN_vkWaitForFences = VkResult (OSK_VKAPI *)(VkDevice, uint32_t, const VkFence *, VkBool32, uint64_t);
using PFN_vkResetFences = VkResult (OSK_VKAPI *)(VkDevice, uint32_t, const VkFence *);
using PFN_vkCreateBuffer = VkResult (OSK_VKAPI *)(VkDevice, const VkBufferCreateInfo *, const void *, VkBuffer *);
using PFN_vkDestroyBuffer = void (OSK_VKAPI *)(VkDevice, VkBuffer, const void *);
using PFN_vkGetBufferMemoryRequirements = void (OSK_VKAPI *)(VkDevice, VkBuffer, VkMemoryRequirements *);
using PFN_vkAllocateMemory = VkResult (OSK_VKAPI *)(VkDevice, const VkMemoryAllocateInfo *, const void *, VkDeviceMemory *);
using PFN_vkFreeMemory = void (OSK_VKAPI *)(VkDevice, VkDeviceMemory, const void *);
using PFN_vkBindBufferMemory = VkResult (OSK_VKAPI *)(VkDevice, VkBuffer, VkDeviceMemory, VkDeviceSize);
using PFN_vkMapMemory = VkResult (OSK_VKAPI *)(VkDevice, VkDeviceMemory, VkDeviceSize, VkDeviceSize, VkFlags, void **);
using PFN_vkUnmapMemory = void (OSK_VKAPI *)(VkDevice, VkDeviceMemory);
using PFN_vkCreateImage = VkResult (OSK_VKAPI *)(VkDevice, const VkImageCreateInfo *, const void *, VkImage *);
using PFN_vkDestroyImage = void (OSK_VKAPI *)(VkDevice, VkImage, const void *);
using PFN_vkGetImageMemoryRequirements = void (OSK_VKAPI *)(VkDevice, VkImage, VkMemoryRequirements *);
using PFN_vkBindImageMemory = VkResult (OSK_VKAPI *)(VkDevice, VkImage, VkDeviceMemory, VkDeviceSize);
using PFN_vkCreateImageView = VkResult (OSK_VKAPI *)(VkDevice, const VkImageViewCreateInfo *, const void *, VkImageView *);
using PFN_vkDestroyImageView = void (OSK_VKAPI *)(VkDevice, VkImageView, const void *);
using PFN_vkCreateSampler = VkResult (OSK_VKAPI *)(VkDevice, const VkSamplerCreateInfo *, const void *, VkSampler *);
using PFN_vkDestroySampler = void (OSK_VKAPI *)(VkDevice, VkSampler, const void *);
using PFN_vkCreateShaderModule = VkResult (OSK_VKAPI *)(VkDevice, const VkShaderModuleCreateInfo *, const void *, VkShaderModule *);
using PFN_vkDestroyShaderModule = void (OSK_VKAPI *)(VkDevice, VkShaderModule, const void *);
using PFN_vkCreateDescriptorSetLayout = VkResult (OSK_VKAPI *)(VkDevice, const VkDescriptorSetLayoutCreateInfo *, const void *, VkDescriptorSetLayout *);
using PFN_vkDestroyDescriptorSetLayout = void (OSK_VKAPI *)(VkDevice, VkDescriptorSetLayout, const void *);
using PFN_vkCreateDescriptorPool = VkResult (OSK_VKAPI *)(VkDevice, const VkDescriptorPoolCreateInfo *, const void *, VkDescriptorPool *);
using PFN_vkDestroyDescriptorPool = void (OSK_VKAPI *)(VkDevice, VkDescriptorPool, const void *);
using PFN_vkAllocateDescriptorSets = VkResult (OSK_VKAPI *)(VkDevice, const VkDescriptorSetAllocateInfo *, VkDescriptorSet *);
using PFN_vkUpdateDescriptorSets = void (OSK_VKAPI *)(VkDevice, uint32_t, const VkWriteDescriptorSet *, uint32_t, const void *);
using PFN_vkCreatePipelineLayout = VkResult (OSK_VKAPI *)(VkDevice, const VkPipelineLayoutCreateInfo *, const void *, VkPipelineLayout *);
using PFN_vkDestroyPipelineLayout = void (OSK_VKAPI *)(VkDevice, VkPipelineLayout, const void *);
using PFN_vkCreateComputePipelines = VkResult (OSK_VKAPI *)(VkDevice, VkPipelineCache, uint32_t, const VkComputePipelineCreateInfo *, const void *, VkPipeline *);
using PFN_vkCreateGraphicsPipelines = VkResult (OSK_VKAPI *)(VkDevice, VkPipelineCache, uint32_t, const VkGraphicsPipelineCreateInfo *, const void *, VkPipeline *);
using PFN_vkDestroyPipeline = void (OSK_VKAPI *)(VkDevice, VkPipeline, const void *);
using PFN_vkCreateRenderPass = VkResult (OSK_VKAPI *)(VkDevice, const VkRenderPassCreateInfo *, const void *, VkRenderPass *);
using PFN_vkDestroyRenderPass = void (OSK_VKAPI *)(VkDevice, VkRenderPass, const void *);
using PFN_vkCreateFramebuffer = VkResult (OSK_VKAPI *)(VkDevice, const VkFramebufferCreateInfo *, const void *, VkFramebuffer *);
using PFN_vkDestroyFramebuffer = void (OSK_VKAPI *)(VkDevice, VkFramebuffer, const void *);
using PFN_vkCmdCopyBuffer = void (OSK_VKAPI *)(VkCommandBuffer, VkBuffer, VkBuffer, uint32_t, const VkBufferCopy *);
using PFN_vkCmdPipelineBarrier = void (OSK_VKAPI *)(VkCommandBuffer, VkFlags, VkFlags, VkFlags, uint32_t, const VkMemoryBarrier *, uint32_t, const void *, uint32_t, const VkImageMemoryBarrier *);
using PFN_vkCmdBindPipeline = void (OSK_VKAPI *)(VkCommandBuffer, int32_t, VkPipeline);
using PFN_vkCmdBindDescriptorSets = void (OSK_VKAPI *)(VkCommandBuffer, int32_t, VkPipelineLayout, uint32_t, uint32_t, const VkDescriptorSet *, uint32_t, const uint32_t *);
using PFN_vkCmdPushConstants = void (OSK_VKAPI *)(VkCommandBuffer, VkPipelineLayout, VkFlags, uint32_t, uint32_t, const void *);
using PFN_vkCmdDispatch = void (OSK_VKAPI *)(VkCommandBuffer, uint32_t, uint32_t, uint32_t);
using PFN_vkCmdDispatchIndirect = void (OSK_VKAPI *)(VkCommandBuffer, VkBuffer, VkDeviceSize);
using PFN_vkCmdBeginRenderPass = void (OSK_VKAPI *)(VkCommandBuffer, const VkRenderPassBeginInfo *, int32_t);
using PFN_vkCmdEndRenderPass = void (OSK_VKAPI *)(VkCommandBuffer);
using PFN_vkCmdSetViewport = void (OSK_VKAPI *)(VkCommandBuffer, uint32_t, uint32_t, const VkViewport *);
using PFN_vkCmdSetScissor = void (OSK_VKAPI *)(VkCommandBuffer, uint32_t, uint32_t, const VkRect2D *);
using PFN_vkCmdBindIndexBuffer = void (OSK_VKAPI *)(VkCommandBuffer, VkBuffer, VkDeviceSize, int32_t);
using PFN_vkCmdDrawIndexedIndirect = void (OSK_VKAPI *)(VkCommandBuffer, VkBuffer, VkDeviceSize, uint32_t, uint32_t);
using PFN_vkCmdDrawIndirect = void (OSK_VKAPI *)(VkCommandBuffer, VkBuffer, VkDeviceSize, uint32_t, uint32_t);

struct Context {
#if defined(_WIN32)
    HMODULE lib = nullptr;
#else
    void *lib = nullptr;
#endif
    PFN_vkGetInstanceProcAddr gipa = nullptr;
    VkInstance inst = nullptr;
    VkPhysicalDevice pd = nullptr;
    VkDevice dev = nullptr;
    VkQueue queue = nullptr;
    uint32_t qfam = 0;
    VkPhysicalDeviceProperties props{};
    VkPhysicalDeviceMemoryProperties memProps{};
    VkDeviceSize deviceLocalBytes = 0;
    std::string gpuName;

#define VKFN(n) PFN_##n n = nullptr
    VKFN(vkEnumerateInstanceExtensionProperties);
    VKFN(vkCreateInstance); VKFN(vkDestroyInstance); VKFN(vkEnumeratePhysicalDevices);
    VKFN(vkGetPhysicalDeviceProperties); VKFN(vkGetPhysicalDeviceFeatures);
    VKFN(vkGetPhysicalDeviceQueueFamilyProperties); VKFN(vkGetPhysicalDeviceMemoryProperties);
    VKFN(vkEnumerateDeviceExtensionProperties);
    VKFN(vkCreateDevice); VKFN(vkGetDeviceProcAddr);
    VKFN(vkDestroyDevice); VKFN(vkGetDeviceQueue); VKFN(vkCreateCommandPool); VKFN(vkDestroyCommandPool);
    VKFN(vkAllocateCommandBuffers); VKFN(vkFreeCommandBuffers); VKFN(vkResetCommandPool);
    VKFN(vkBeginCommandBuffer); VKFN(vkEndCommandBuffer); VKFN(vkQueueSubmit); VKFN(vkQueueWaitIdle);
    VKFN(vkCreateFence); VKFN(vkDestroyFence); VKFN(vkWaitForFences); VKFN(vkResetFences);
    VKFN(vkCreateBuffer); VKFN(vkDestroyBuffer); VKFN(vkGetBufferMemoryRequirements);
    VKFN(vkAllocateMemory); VKFN(vkFreeMemory); VKFN(vkBindBufferMemory);
    VKFN(vkMapMemory); VKFN(vkUnmapMemory);
    VKFN(vkCreateImage); VKFN(vkDestroyImage); VKFN(vkGetImageMemoryRequirements); VKFN(vkBindImageMemory);
    VKFN(vkCreateImageView); VKFN(vkDestroyImageView);
    VKFN(vkCreateSampler); VKFN(vkDestroySampler);
    VKFN(vkCreateShaderModule); VKFN(vkDestroyShaderModule);
    VKFN(vkCreateDescriptorSetLayout); VKFN(vkDestroyDescriptorSetLayout);
    VKFN(vkCreateDescriptorPool); VKFN(vkDestroyDescriptorPool);
    VKFN(vkAllocateDescriptorSets); VKFN(vkUpdateDescriptorSets);
    VKFN(vkCreatePipelineLayout); VKFN(vkDestroyPipelineLayout);
    VKFN(vkCreateComputePipelines); VKFN(vkCreateGraphicsPipelines); VKFN(vkDestroyPipeline);
    VKFN(vkCreateRenderPass); VKFN(vkDestroyRenderPass);
    VKFN(vkCreateFramebuffer); VKFN(vkDestroyFramebuffer);
    VKFN(vkCmdCopyBuffer); VKFN(vkCmdPipelineBarrier);
    VKFN(vkCmdBindPipeline); VKFN(vkCmdBindDescriptorSets); VKFN(vkCmdPushConstants);
    VKFN(vkCmdDispatch); VKFN(vkCmdDispatchIndirect);
    VKFN(vkCmdBeginRenderPass); VKFN(vkCmdEndRenderPass);
    VKFN(vkCmdSetViewport); VKFN(vkCmdSetScissor);
    VKFN(vkCmdBindIndexBuffer); VKFN(vkCmdDrawIndexedIndirect); VKFN(vkCmdDrawIndirect);
#undef VKFN

    ~Context() { destroy(); }

    void close_lib() {
        if (!lib) return;
#if defined(_WIN32)
        FreeLibrary(lib);
#else
        dlclose(lib);
#endif
        lib = nullptr;
    }

    void destroy() {
        if (dev && vkQueueWaitIdle) vkQueueWaitIdle(queue);
        if (dev && vkDestroyDevice) { vkDestroyDevice(dev, nullptr); dev = nullptr; }
        if (inst && vkDestroyInstance) { vkDestroyInstance(inst, nullptr); inst = nullptr; }
        close_lib();
    }

    bool try_open_lib(const char *path) {
#if defined(_WIN32)
        lib = LoadLibraryA(path);
        if (!lib) return false;
        gipa = (PFN_vkGetInstanceProcAddr)(void *)GetProcAddress(lib, "vkGetInstanceProcAddr");
#else
        lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
        if (!lib) return false;
        gipa = (PFN_vkGetInstanceProcAddr)dlsym(lib, "vkGetInstanceProcAddr");
#endif
        if (!gipa) { close_lib(); return false; }
        vkCreateInstance = (PFN_vkCreateInstance)gipa(nullptr, "vkCreateInstance");
        vkEnumerateInstanceExtensionProperties = (PFN_vkEnumerateInstanceExtensionProperties)gipa(nullptr, "vkEnumerateInstanceExtensionProperties");
        if (!vkCreateInstance) { close_lib(); return false; }

        bool has_port_enum = false;
        if (vkEnumerateInstanceExtensionProperties) {
            uint32_t n = 0;
            if (vkEnumerateInstanceExtensionProperties(nullptr, &n, nullptr) == VK_SUCCESS && n > 0) {
                std::vector<VkExtensionProperties> exts(n);
                if (vkEnumerateInstanceExtensionProperties(nullptr, &n, exts.data()) == VK_SUCCESS) {
                    for (const auto &e : exts)
                        if (std::strcmp(e.extensionName, "VK_KHR_portability_enumeration") == 0) has_port_enum = true;
                }
            }
        }
        VkApplicationInfo ai{};
        ai.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        ai.pApplicationName = "osk-pvs";
        ai.apiVersion = VK_API_VERSION_1_1;
        VkInstanceCreateInfo ici{};
        ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        ici.pApplicationInfo = &ai;
        const char *port_ext = "VK_KHR_portability_enumeration";
        if (has_port_enum) {
            ici.flags = VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
            ici.enabledExtensionCount = 1;
            ici.ppEnabledExtensionNames = &port_ext;
        }
        VkResult r = vkCreateInstance(&ici, nullptr, &inst);
        if (r != VK_SUCCESS && has_port_enum) {
            ici.flags = 0; ici.enabledExtensionCount = 0; ici.ppEnabledExtensionNames = nullptr;
            r = vkCreateInstance(&ici, nullptr, &inst);
        }
        if (r != VK_SUCCESS || !inst) { inst = nullptr; close_lib(); return false; }

        // Check if this loader actually exposes at least one usable physical device
        vkDestroyInstance = (PFN_vkDestroyInstance)gipa(inst, "vkDestroyInstance");
        vkEnumeratePhysicalDevices = (PFN_vkEnumeratePhysicalDevices)gipa(inst, "vkEnumeratePhysicalDevices");
        uint32_t npd = 0;
        if (!vkEnumeratePhysicalDevices || vkEnumeratePhysicalDevices(inst, &npd, nullptr) != VK_SUCCESS || npd == 0) {
            if (vkDestroyInstance) vkDestroyInstance(inst, nullptr);
            inst = nullptr;
            close_lib();
            return false;
        }
        return true;
    }

    bool init() {
        std::vector<std::string> cands;
#if defined(_WIN32)
        cands.push_back("vulkan-1.dll");
#elif defined(__APPLE__)
        // Search next to executable, VULKAN_SDK, Homebrew, system paths
        uint32_t esz = 0;
        _NSGetExecutablePath(nullptr, &esz);
        if (esz > 0) {
            std::string exe(esz, '\0');
            if (_NSGetExecutablePath(exe.data(), &esz) == 0) {
                size_t sl = exe.find_last_of('/');
                if (sl != std::string::npos) {
                    std::string dir = exe.substr(0, sl);
                    cands.push_back(dir + "/libMoltenVK.dylib");
                    cands.push_back(dir + "/libvulkan.1.dylib");
                }
            }
        }
        if (const char *sdk = std::getenv("VULKAN_SDK")) {
            cands.push_back(std::string(sdk) + "/lib/libvulkan.1.dylib");
            cands.push_back(std::string(sdk) + "/lib/libMoltenVK.dylib");
        }
        cands.push_back("libvulkan.1.dylib");
        cands.push_back("/opt/homebrew/opt/molten-vk/lib/libMoltenVK.dylib");
        cands.push_back("/opt/homebrew/lib/libMoltenVK.dylib");
        cands.push_back("/usr/local/opt/molten-vk/lib/libMoltenVK.dylib");
        cands.push_back("/usr/local/lib/libMoltenVK.dylib");
        cands.push_back("libMoltenVK.dylib");
#else
        cands.push_back("libvulkan.so.1");
        cands.push_back("libvulkan.so");
#endif
        for (const std::string &p : cands)
            if (try_open_lib(p.c_str())) break;
        if (!inst) return false;

#define LOAD_I(n) n = (PFN_##n)gipa(inst, #n)
        LOAD_I(vkGetPhysicalDeviceProperties);
        LOAD_I(vkGetPhysicalDeviceFeatures);
        LOAD_I(vkGetPhysicalDeviceQueueFamilyProperties);
        LOAD_I(vkGetPhysicalDeviceMemoryProperties);
        LOAD_I(vkEnumerateDeviceExtensionProperties);
        LOAD_I(vkCreateDevice);
        LOAD_I(vkGetDeviceProcAddr);
#undef LOAD_I
        if (!vkGetPhysicalDeviceProperties || !vkGetPhysicalDeviceFeatures ||
            !vkGetPhysicalDeviceQueueFamilyProperties || !vkGetPhysicalDeviceMemoryProperties ||
            !vkCreateDevice || !vkGetDeviceProcAddr) {
            destroy();
            return false;
        }

        uint32_t npd = 0;
        vkEnumeratePhysicalDevices(inst, &npd, nullptr);
        std::vector<VkPhysicalDevice> pds(npd);
        vkEnumeratePhysicalDevices(inst, &npd, pds.data());

        // Prefer discrete GPU > integrated GPU > virtual GPU > other > CPU
        auto rank_type = [](int32_t t) -> int {
            if (t == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) return 4;
            if (t == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) return 3;
            if (t == VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU) return 2;
            if (t == VK_PHYSICAL_DEVICE_TYPE_CPU) return 0;
            return 1;
        };
        int best_rank = -1;
        for (auto cand : pds) {
            VkPhysicalDeviceFeatures ft{};
            vkGetPhysicalDeviceFeatures(cand, &ft);
            if (!ft.fragmentStoresAndAtomics) continue;
            uint32_t nq = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(cand, &nq, nullptr);
            std::vector<VkQueueFamilyProperties> qps(nq);
            vkGetPhysicalDeviceQueueFamilyProperties(cand, &nq, qps.data());
            uint32_t found_q = UINT32_MAX;
            for (uint32_t qi = 0; qi < nq; qi++) {
                if ((qps[qi].queueFlags & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)) ==
                    (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)) {
                    found_q = qi;
                    break;
                }
            }
            if (found_q == UINT32_MAX) continue;
            VkPhysicalDeviceProperties cp{};
            vkGetPhysicalDeviceProperties(cand, &cp);
            int r = rank_type(cp.deviceType);
            if (r > best_rank) {
                best_rank = r;
                pd = cand;
                qfam = found_q;
                props = cp;
            }
        }
        if (!pd) { destroy(); return false; }

        gpuName = props.deviceName;
        vkGetPhysicalDeviceMemoryProperties(pd, &memProps);
        deviceLocalBytes = 0;
        for (uint32_t i = 0; i < memProps.memoryHeapCount; i++)
            if (memProps.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT)
                deviceLocalBytes = std::max(deviceLocalBytes, memProps.memoryHeaps[i].size);

        // Enable VK_KHR_portability_subset if advertised (required by spec on MoltenVK)
        std::vector<const char *> dev_exts;
        if (vkEnumerateDeviceExtensionProperties) {
            uint32_t ne = 0;
            if (vkEnumerateDeviceExtensionProperties(pd, nullptr, &ne, nullptr) == VK_SUCCESS && ne > 0) {
                std::vector<VkExtensionProperties> exts(ne);
                if (vkEnumerateDeviceExtensionProperties(pd, nullptr, &ne, exts.data()) == VK_SUCCESS) {
                    for (const auto &e : exts)
                        if (std::strcmp(e.extensionName, "VK_KHR_portability_subset") == 0)
                            dev_exts.push_back("VK_KHR_portability_subset");
                }
            }
        }

        float prio = 1.f;
        VkDeviceQueueCreateInfo qci{};
        qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        qci.queueFamilyIndex = qfam; qci.queueCount = 1; qci.pQueuePriorities = &prio;
        VkPhysicalDeviceFeatures en{};
        en.fragmentStoresAndAtomics = VK_TRUE;
        VkDeviceCreateInfo dci{};
        dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
        dci.queueCreateInfoCount = 1; dci.pQueueCreateInfos = &qci;
        dci.enabledExtensionCount = (uint32_t)dev_exts.size();
        dci.ppEnabledExtensionNames = dev_exts.empty() ? nullptr : dev_exts.data();
        dci.pEnabledFeatures = &en;
        if (vkCreateDevice(pd, &dci, nullptr, &dev) != VK_SUCCESS || !dev) { destroy(); return false; }

#define LOAD_D(n) n = (PFN_##n)vkGetDeviceProcAddr(dev, #n)
        LOAD_D(vkDestroyDevice); LOAD_D(vkGetDeviceQueue); LOAD_D(vkCreateCommandPool); LOAD_D(vkDestroyCommandPool);
        LOAD_D(vkAllocateCommandBuffers); LOAD_D(vkFreeCommandBuffers); LOAD_D(vkResetCommandPool);
        LOAD_D(vkBeginCommandBuffer); LOAD_D(vkEndCommandBuffer); LOAD_D(vkQueueSubmit); LOAD_D(vkQueueWaitIdle);
        LOAD_D(vkCreateFence); LOAD_D(vkDestroyFence); LOAD_D(vkWaitForFences); LOAD_D(vkResetFences);
        LOAD_D(vkCreateBuffer);
        LOAD_D(vkDestroyBuffer); LOAD_D(vkGetBufferMemoryRequirements);
        LOAD_D(vkAllocateMemory); LOAD_D(vkFreeMemory); LOAD_D(vkBindBufferMemory);
        LOAD_D(vkMapMemory); LOAD_D(vkUnmapMemory);
        LOAD_D(vkCreateImage); LOAD_D(vkDestroyImage); LOAD_D(vkGetImageMemoryRequirements); LOAD_D(vkBindImageMemory);
        LOAD_D(vkCreateImageView); LOAD_D(vkDestroyImageView);
        LOAD_D(vkCreateSampler); LOAD_D(vkDestroySampler);
        LOAD_D(vkCreateShaderModule); LOAD_D(vkDestroyShaderModule);
        LOAD_D(vkCreateDescriptorSetLayout); LOAD_D(vkDestroyDescriptorSetLayout);
        LOAD_D(vkCreateDescriptorPool); LOAD_D(vkDestroyDescriptorPool);
        LOAD_D(vkAllocateDescriptorSets); LOAD_D(vkUpdateDescriptorSets);
        LOAD_D(vkCreatePipelineLayout); LOAD_D(vkDestroyPipelineLayout);
        LOAD_D(vkCreateComputePipelines); LOAD_D(vkCreateGraphicsPipelines); LOAD_D(vkDestroyPipeline);
        LOAD_D(vkCreateRenderPass); LOAD_D(vkDestroyRenderPass);
        LOAD_D(vkCreateFramebuffer); LOAD_D(vkDestroyFramebuffer);
        LOAD_D(vkCmdCopyBuffer); LOAD_D(vkCmdPipelineBarrier);
        LOAD_D(vkCmdBindPipeline); LOAD_D(vkCmdBindDescriptorSets); LOAD_D(vkCmdPushConstants);
        LOAD_D(vkCmdDispatch); LOAD_D(vkCmdDispatchIndirect);
        LOAD_D(vkCmdBeginRenderPass); LOAD_D(vkCmdEndRenderPass);
        LOAD_D(vkCmdSetViewport); LOAD_D(vkCmdSetScissor);
        LOAD_D(vkCmdBindIndexBuffer); LOAD_D(vkCmdDrawIndexedIndirect); LOAD_D(vkCmdDrawIndirect);
#undef LOAD_D
        if (!vkGetDeviceQueue || !vkCmdDrawIndexedIndirect || !vkCmdDispatchIndirect) { destroy(); return false; }
        vkGetDeviceQueue(dev, qfam, 0, &queue);
        return true;
    }

    uint32_t find_mem(uint32_t bits, VkFlags req) const {
        for (uint32_t i = 0; i < memProps.memoryTypeCount; i++)
            if ((bits & (1u << i)) && (memProps.memoryTypes[i].propertyFlags & req) == req) return i;
        return UINT32_MAX;
    }

    struct Buf { VkBuffer b = 0; VkDeviceMemory m = 0; VkDeviceSize sz = 0; void *mapped = nullptr; };
    bool make_buf(VkDeviceSize sz, VkFlags usage, VkFlags req, Buf &r) const {
        r = {};
        if (sz < 16) sz = 16;
        r.sz = sz;
        VkBufferCreateInfo ci{};
        ci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO; ci.size = sz; ci.usage = usage; ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        if (vkCreateBuffer(dev, &ci, nullptr, &r.b) != VK_SUCCESS) return false;
        VkMemoryRequirements mr{};
        vkGetBufferMemoryRequirements(dev, r.b, &mr);
        uint32_t mt = find_mem(mr.memoryTypeBits, req);
        if (mt == UINT32_MAX) mt = find_mem(mr.memoryTypeBits, req & ~VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
        if (mt == UINT32_MAX) mt = find_mem(mr.memoryTypeBits, req & ~VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (mt == UINT32_MAX) { vkDestroyBuffer(dev, r.b, nullptr); r = {}; return false; }
        VkMemoryAllocateInfo ai{};
        ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO; ai.allocationSize = mr.size; ai.memoryTypeIndex = mt;
        if (vkAllocateMemory(dev, &ai, nullptr, &r.m) != VK_SUCCESS) { vkDestroyBuffer(dev, r.b, nullptr); r = {}; return false; }
        if (vkBindBufferMemory(dev, r.b, r.m, 0) != VK_SUCCESS) { free_buf(r); return false; }
        if (req & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) {
            if (vkMapMemory(dev, r.m, 0, sz, 0, &r.mapped) != VK_SUCCESS) { free_buf(r); return false; }
        }
        return true;
    }
    void free_buf(Buf &r) const {
        if (r.mapped) vkUnmapMemory(dev, r.m);
        if (r.b) vkDestroyBuffer(dev, r.b, nullptr);
        if (r.m) vkFreeMemory(dev, r.m, nullptr);
        r = {};
    }
    bool upload_dev(VkCommandPool pool, const void *data, VkDeviceSize sz, VkFlags usage, Buf &dst) const {
        if (sz < 16) sz = 16;
        Buf stg;
        if (!make_buf(sz, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, stg))
            return false;
        if (data) std::memcpy(stg.mapped, data, (size_t)sz);
        else std::memset(stg.mapped, 0, (size_t)sz);
        if (!make_buf(sz, usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, dst)) {
            free_buf(stg);
            return false;
        }
        VkCommandBuffer cb = nullptr;
        VkCommandBufferAllocateInfo cai{};
        cai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        cai.commandPool = pool; cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; cai.commandBufferCount = 1;
        vkAllocateCommandBuffers(dev, &cai, &cb);
        VkCommandBufferBeginInfo bi{};
        bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO; bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(cb, &bi);
        VkBufferCopy cp{0, 0, sz};
        vkCmdCopyBuffer(cb, stg.b, dst.b, 1, &cp);
        vkEndCommandBuffer(cb);
        VkSubmitInfo si{};
        si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO; si.commandBufferCount = 1; si.pCommandBuffers = &cb;
        vkQueueSubmit(queue, 1, &si, 0);
        vkQueueWaitIdle(queue);
        vkFreeCommandBuffers(dev, pool, 1, &cb);
        free_buf(stg);
        return true;
    }

    struct Img { VkImage im = 0; VkDeviceMemory m = 0; VkImageView v = 0; uint32_t w = 0, h = 0; };
    bool make_img(uint32_t w, uint32_t h, int32_t fmt, VkFlags usage, VkFlags asp, Img &r) const {
        r = {}; r.w = w; r.h = h;
        VkImageCreateInfo ci{};
        ci.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ci.imageType = VK_IMAGE_TYPE_2D; ci.format = fmt; ci.extent = {w, h, 1};
        ci.mipLevels = 1; ci.arrayLayers = 1; ci.samples = VK_SAMPLE_COUNT_1_BIT;
        ci.tiling = VK_IMAGE_TILING_OPTIMAL; ci.usage = usage; ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        if (vkCreateImage(dev, &ci, nullptr, &r.im) != VK_SUCCESS) return false;
        VkMemoryRequirements mr{};
        vkGetImageMemoryRequirements(dev, r.im, &mr);
        uint32_t mt = find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (mt == UINT32_MAX) mt = find_mem(mr.memoryTypeBits, 0);
        VkMemoryAllocateInfo ai{};
        ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO; ai.allocationSize = mr.size; ai.memoryTypeIndex = mt;
        if (vkAllocateMemory(dev, &ai, nullptr, &r.m) != VK_SUCCESS) { free_img(r); return false; }
        if (vkBindImageMemory(dev, r.im, r.m, 0) != VK_SUCCESS) { free_img(r); return false; }
        VkImageViewCreateInfo vi{};
        vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vi.image = r.im; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = fmt;
        vi.subresourceRange = {asp, 0, 1, 0, 1};
        if (vkCreateImageView(dev, &vi, nullptr, &r.v) != VK_SUCCESS) { free_img(r); return false; }
        return true;
    }
    void free_img(Img &r) const {
        if (r.v) vkDestroyImageView(dev, r.v, nullptr);
        if (r.im) vkDestroyImage(dev, r.im, nullptr);
        if (r.m) vkFreeMemory(dev, r.m, nullptr);
        r = {};
    }
    VkShaderModule make_spv(const uint32_t *code, size_t bytes) const {
        VkShaderModuleCreateInfo ci{};
        ci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO; ci.codeSize = bytes; ci.pCode = code;
        VkShaderModule m = 0;
        vkCreateShaderModule(dev, &ci, nullptr, &m);
        return m;
    }
};

} // namespace pvs_vk
