# Compute Shader Notes and also typing practice

## Introduction

Older APIs like OpenGL, compute shaders are mandatory.
In Vulkan, compute shader support is mandatory.

GPGPU: doing general computation, traditionally something that has been done by the CPU, can now be done in the GPU in real time.
examples:
- image manipulation
- visibility testing
- post processing
- advanced lighting calculations
- physics(particle system)
- or "headless" systems like AI

## Advantages

- offloading work from CPU
- not requiring to move data from the CPU's main memory to the GPU
- better fit for parallel operations

## Vulkan Pipeline

- compute is completely separated from the graphics part of the pipeline


## example explaination

- GPU based particle system
- traditional CPU based particle system that uses the computer's main memory
- after updating the particles, the vertex information needs to be sent to the GPU's memory again which is very costly
- no matter what workaround you do, you still need to make a round-trip to the CPU to update the particles
- if the particle system is GPU based, there is no longer required
- all updates will be done in the GPU, verticies are uploaded only once
- in the CPU approach, there is always going to be a limitation by the PCI-express bandwidth
- in GPU based approach, the particles can be updated in parallel to rendering part of the graphics pipeline(async compute)

