#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_stdinc.h>
#include <stdbool.h>
#include <stddef.h>
#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

typedef struct {
    float x, y, z;
    float r, g, b, a;
} Vertex;

typedef struct {
    SDL_GPUBuffer *vertex_buffer;
    SDL_GPUBuffer *index_buffer;
} Mesh;

static SDL_Window *window = NULL;
static SDL_Renderer *renderer = NULL;
static SDL_GPUDevice *device = NULL;

SDL_GPUBuffer *vertex_buffer;
SDL_GPUBuffer *index_buffer;
SDL_GPUTransferBuffer *v_transfer_buffer;
SDL_GPUTransferBuffer *i_transfer_buffer;

SDL_GPUShader* vertexShader;
SDL_GPUShader* fragmentShader;

SDL_GPUGraphicsPipeline *graphicsPipeline;

#define WIN_W 800
#define WIN_H 600


static Vertex vertices[] = {
    { 0.5f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f },
    { -0.5f, -0.5f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f },
    { 0.5f, -0.5f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f },
    { -0.5f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f }
};

static Uint16 indicies[] = {
    0, 1, 2,
    0, 3, 1
};

SDL_AppResult SDL_AppInit(void **appstate, int argc, char *argv[]) {
    SDL_SetAppMetadata("game", "0.1.0", "io.breadlol.game");

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("failed to init sdl: %s", SDL_GetError());
        return SDL_APP_FAILURE;
    }

    window = SDL_CreateWindow("game", WIN_W, WIN_H, 0);
    if (!window) {
        SDL_Log("failed to create window: %s", SDL_GetError());
        return SDL_APP_FAILURE;
    }

    device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, true, NULL);
    if (!device) {
        SDL_Log("failed to create device: %s", SDL_GetError());
        return SDL_APP_FAILURE;
    }

    SDL_ClaimWindowForGPUDevice(device, window);

    // create vertex buffer
    SDL_GPUBufferCreateInfo v_buffer_info = {
        .size = sizeof(vertices),
        .usage = SDL_GPU_BUFFERUSAGE_VERTEX
    };
    vertex_buffer = SDL_CreateGPUBuffer(device, &v_buffer_info);

    SDL_GPUTransferBufferCreateInfo transfer_info = {
        .size = sizeof(vertices),
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD
    };
    v_transfer_buffer = SDL_CreateGPUTransferBuffer(device, &transfer_info);

    Vertex *data = (Vertex*)SDL_MapGPUTransferBuffer(device, v_transfer_buffer, false);

    SDL_memcpy(data, vertices, sizeof(vertices));
    SDL_UnmapGPUTransferBuffer(device, v_transfer_buffer);

    // create index buffer
    SDL_GPUBufferCreateInfo i_buffer_info = {
        .size = sizeof(indicies),
        .usage = SDL_GPU_BUFFERUSAGE_INDEX
    };
    index_buffer = SDL_CreateGPUBuffer(device, &i_buffer_info);

    SDL_GPUTransferBufferCreateInfo i_transfer_info = {
        .size = sizeof(indicies),
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD
    };
    i_transfer_buffer = SDL_CreateGPUTransferBuffer(device, &i_transfer_info);

    Uint16 *i_data = (Uint16*)SDL_MapGPUTransferBuffer(device, i_transfer_buffer, false);

    SDL_memcpy(i_data, indicies, sizeof(indicies));
    SDL_UnmapGPUTransferBuffer(device, i_transfer_buffer);

    // copypass
    SDL_GPUCommandBuffer *command_buffer = SDL_AcquireGPUCommandBuffer(device);
    SDL_GPUCopyPass *copy_pass = SDL_BeginGPUCopyPass(command_buffer);

    // upload vertex buffer
    SDL_GPUTransferBufferLocation location = {
        .transfer_buffer = v_transfer_buffer,
        .offset = 0
    };

    SDL_GPUBufferRegion region = {
        .buffer = vertex_buffer,
        .size = sizeof(vertices),
        .offset = 0
    };

    SDL_UploadToGPUBuffer(copy_pass, &location, &region, true);

    // upload index buffer
    SDL_GPUTransferBufferLocation i_location = {
        .transfer_buffer = i_transfer_buffer,
        .offset = 0
    };

    SDL_GPUBufferRegion i_region = {
        .buffer = index_buffer,
        .size = sizeof(indicies),
        .offset = 0
    };

    SDL_UploadToGPUBuffer(copy_pass, &i_location, &i_region, true);

    SDL_EndGPUCopyPass(copy_pass);
    SDL_SubmitGPUCommandBuffer(command_buffer);

    // vertex shader
    size_t vertexCodeSize;
    void* vertexCode = SDL_LoadFile("shaders/vertex.spv", &vertexCodeSize);

    SDL_GPUShaderCreateInfo vertexInfo = {
        .code = (Uint8*)vertexCode,
        .code_size = vertexCodeSize,
        .entrypoint = "main",
        .format = SDL_GPU_SHADERFORMAT_SPIRV,
        .stage = SDL_GPU_SHADERSTAGE_VERTEX,
        .num_samplers = 0,
        .num_storage_buffers = 0,
        .num_storage_textures = 0,
        .num_uniform_buffers = 0,
    };
    vertexShader = SDL_CreateGPUShader(device, &vertexInfo);

    SDL_free(vertexCode);

    // fragment shader
    size_t fragmentCodeSize;
    void* fragmentCode = SDL_LoadFile("shaders/fragment.spv", &fragmentCodeSize);

    SDL_GPUShaderCreateInfo fragmentInfo = {
        .code = (Uint8*)fragmentCode,
        .code_size = fragmentCodeSize,
        .entrypoint = "main",
        .format = SDL_GPU_SHADERFORMAT_SPIRV,
        .stage = SDL_GPU_SHADERSTAGE_FRAGMENT,
        .num_samplers = 0,
        .num_storage_buffers = 0,
        .num_storage_textures = 0,
        .num_uniform_buffers = 0,
    };
    fragmentShader = SDL_CreateGPUShader(device, &fragmentInfo);

    SDL_free(fragmentCode);

    // attributes
    SDL_GPUVertexBufferDescription vertexBufferDescriptions[1];
    vertexBufferDescriptions[0] = (SDL_GPUVertexBufferDescription){
        .slot = 0,
        .input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX,
        .instance_step_rate = 0,
        .pitch = sizeof(Vertex)
    };

    SDL_GPUVertexAttribute vertexAttributes[2];
    vertexAttributes[0] = (SDL_GPUVertexAttribute){
        .buffer_slot = 0,
        .location = 0,
        .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3,
        .offset = 0
    };

    vertexAttributes[1] = (SDL_GPUVertexAttribute){
        .buffer_slot = 0,
        .location = 1,
        .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4,
        .offset = sizeof(float) * 3
    };

    SDL_GPUColorTargetDescription colorTargetDescriptions[1];
    colorTargetDescriptions[0] = (SDL_GPUColorTargetDescription){
        .format = SDL_GetGPUSwapchainTextureFormat(device, window)
    };

    SDL_GPUGraphicsPipelineCreateInfo pipelineInfo = {
        .vertex_shader = vertexShader,
        .fragment_shader = fragmentShader,
        .primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
        .vertex_input_state = {
            .num_vertex_buffers = 1,
            .vertex_buffer_descriptions = vertexBufferDescriptions,
            .num_vertex_attributes = 2,
            .vertex_attributes = vertexAttributes,
        },
        .target_info = {
            .num_color_targets = 1,
            .color_target_descriptions = colorTargetDescriptions
        },
    };

    // graphics pipeline
    graphicsPipeline = SDL_CreateGPUGraphicsPipeline(device, &pipelineInfo);
    if (!graphicsPipeline) {
        SDL_Log("failed to create graphics pipeline: %s", SDL_GetError());
        return SDL_APP_FAILURE;
    }

    SDL_ReleaseGPUShader(device, vertexShader);
    SDL_ReleaseGPUShader(device, fragmentShader);

    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppEvent(void *appstate, SDL_Event *event) {
    if (event->type == SDL_EVENT_QUIT) {
        return SDL_APP_SUCCESS;
    }
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppIterate(void *appstate) {
    SDL_GPUCommandBuffer *command_buffer = SDL_AcquireGPUCommandBuffer(device);

    SDL_GPUTexture * swapchain_texture;
    Uint32 width, height;
    SDL_WaitAndAcquireGPUSwapchainTexture(command_buffer, window, &swapchain_texture, &width, &height);
    if (!swapchain_texture) {
        SDL_Log("failed to acquire swapchain texture: %s", SDL_GetError());
        SDL_SubmitGPUCommandBuffer(command_buffer);
        return SDL_APP_FAILURE;
    }

    SDL_GPUColorTargetInfo color_target_info = {
        .clear_color = {255/255.0f, 219/255.0f, 187/255.0f, 255/255.0f},
        .load_op = SDL_GPU_LOADOP_CLEAR,
        .store_op = SDL_GPU_STOREOP_STORE,
        .texture = swapchain_texture
    };

    SDL_GPURenderPass *render_pass = SDL_BeginGPURenderPass(command_buffer, &color_target_info, 1, NULL);

    SDL_BindGPUGraphicsPipeline(render_pass, graphicsPipeline);

    SDL_GPUBufferBinding vertex_binding = {
        .buffer = vertex_buffer,
        .offset = 0
    };

    SDL_BindGPUVertexBuffers(render_pass, 0, &vertex_binding, 1);

    SDL_GPUBufferBinding index_binding = {
        .buffer = index_buffer,
        .offset = 0
    };

    SDL_BindGPUIndexBuffer(render_pass, &index_binding, SDL_GPU_INDEXELEMENTSIZE_16BIT);

    SDL_DrawGPUIndexedPrimitives(render_pass, 6, 2, 0, 0, 0);

    SDL_EndGPURenderPass(render_pass);
    SDL_SubmitGPUCommandBuffer(command_buffer);
    return SDL_APP_CONTINUE;
}

void SDL_AppQuit(void *appstate, SDL_AppResult result) {
    SDL_UnmapGPUTransferBuffer(device, v_transfer_buffer);
    SDL_ReleaseGPUBuffer(device, vertex_buffer);
    SDL_ReleaseWindowFromGPUDevice(device, window);
    SDL_DestroyGPUDevice(device);
    SDL_DestroyWindow(window);
}
