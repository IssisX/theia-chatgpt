#include "draw.hpp"
#include "particles_vert.hpp"
#include "particles_frag.hpp"
namespace forge {
void ParticleDraw::init(Gpu& owner,VkFormat format){
        reset(); gpu=&owner;
        VkPushConstantRange range{VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(Camera)};
        VkPipelineLayoutCreateInfo lc{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO}; lc.setLayoutCount=1; lc.pSetLayouts=&gpu->layout;
        lc.pushConstantRangeCount=1; lc.pPushConstantRanges=&range; check(vkCreatePipelineLayout(gpu->device,&lc,nullptr,&layout),"graphics layout");
        VkShaderModule vs=gpu->shader(particles_vert,sizeof(particles_vert)), fs=gpu->shader(particles_frag,sizeof(particles_frag));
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
        pc.pMultisampleState=&ms; pc.pDepthStencilState=&ds; pc.pColorBlendState=&blend; pc.pDynamicState=&dyn; pc.layout=layout;
        auto result=vkCreateGraphicsPipelines(gpu->device,VK_NULL_HANDLE,1,&pc,nullptr,&pipeline);
        vkDestroyShaderModule(gpu->device,vs,nullptr); vkDestroyShaderModule(gpu->device,fs,nullptr); check(result,"graphics pipeline");
    }
void ParticleDraw::reset(){
    if(gpu){
        if(pipeline) vkDestroyPipeline(gpu->device,pipeline,nullptr);
        if(layout) vkDestroyPipelineLayout(gpu->device,layout,nullptr);
    }
    pipeline=VK_NULL_HANDLE; layout=VK_NULL_HANDLE; gpu=nullptr;
}
void ParticleDraw::record(VkExtent2D extent,VkImageView colorView,VkImageView depthView,const Camera& camera){
    VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    color.imageView=colorView; color.imageLayout=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL; color.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp=VK_ATTACHMENT_STORE_OP_STORE; color.clearValue.color={{0.0f,0.0f,0.0f,1.0f}};
    VkRenderingAttachmentInfo dep{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    dep.imageView=depthView; dep.imageLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    dep.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR; dep.storeOp=VK_ATTACHMENT_STORE_OP_DONT_CARE; dep.clearValue.depthStencil={1,0};
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea.extent=extent; ri.layerCount=1; ri.colorAttachmentCount=1; ri.pColorAttachments=&color; ri.pDepthAttachment=&dep;
    vkCmdBeginRendering(gpu->command,&ri);
    VkViewport viewport{0,0,float(extent.width),float(extent.height),0,1};
    VkRect2D scissor{{0,0},extent};
    vkCmdSetViewport(gpu->command,0,1,&viewport); vkCmdSetScissor(gpu->command,0,1,&scissor);
    vkCmdBindPipeline(gpu->command,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline);
    vkCmdBindDescriptorSets(gpu->command,VK_PIPELINE_BIND_POINT_GRAPHICS,layout,0,1,&gpu->descriptors,0,nullptr);
    vkCmdPushConstants(gpu->command,layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(camera),&camera);
    vkCmdDraw(gpu->command,6,gpu->size(),0,0);
    vkCmdEndRendering(gpu->command);
}
}
