// Copyright 2024-2025 NVIDIA Corporation
// SPDX-License-Identifier: Apache-2.0

#include "SSAOPass.h"
#include <algorithm>
#include <cmath>
#include <random>

#include "detail/parallel_for.h"

namespace tsd::rendering {

// Helper functions for matrix construction ///////////////////////////////////

tsd::math::mat4 buildViewMatrix(const tsd::math::float3 &position,
    const tsd::math::float3 &lookDirection,
    const tsd::math::float3 &up)
{
  tsd::math::float3 forward =
      tsd::math::normalize(-lookDirection); // OpenGL convention: -Z is forward
  tsd::math::float3 right = tsd::math::normalize(tsd::math::cross(up, forward));
  tsd::math::float3 realUp = tsd::math::cross(forward, right);

  tsd::math::mat4 view{1.0f};
  view[0] = tsd::math::float4(right, 0.0f);
  view[1] = tsd::math::float4(realUp, 0.0f);
  view[2] = tsd::math::float4(forward, 0.0f);
  view[3] = tsd::math::float4(0.0f, 0.0f, 0.0f, 1.0f);

  // Apply translation
  tsd::math::mat4 translation{1.0f};
  translation[3] = tsd::math::float4(-position, 1.0f);

  return view * translation;
}

tsd::math::mat4 buildProjectionMatrix(
    float fovY, float aspectRatio, float nearPlane, float farPlane)
{
  const float tanHalfFovY =
      std::tan(fovY * 0.5f * 3.14159265f / 180.0f); // Convert to radians

  tsd::math::mat4 proj{0.0f};
  proj[0][0] = 1.0f / (aspectRatio * tanHalfFovY);
  proj[1][1] = 1.0f / tanHalfFovY;
  proj[2][2] = -(farPlane + nearPlane) / (farPlane - nearPlane);
  proj[2][3] = -1.0f;
  proj[3][2] = -(2.0f * farPlane * nearPlane) / (farPlane - nearPlane);

  return proj;
}

// Thrust kernels /////////////////////////////////////////////////////////////

void computeAO(RenderBuffers &bufs,
    const CameraConfig &camera,
    tsd::math::uint2 size,
    float *aoBuffer,
    int kernelSize,
    int sampleCount,
    float *kernel,
    float radius,
    float bias)
{
  detail::parallel_for(
      bufs.stream, 0u, uint32_t(size.x * size.y), [=] DEVICE_FCN(uint32_t i) {
        const uint32_t y = i / size.x;
        const uint32_t x = i % size.x;

        // Get depth at current pixel
        const float depth = bufs.depth[i];

        if (depth >= 1.0f) {
          // Sky/background pixel - no occlusion
          aoBuffer[i] = 1.0f;
          return;
        }

        // Convert screen coordinates to normalized device coordinates [-1, 1]
        const float ndcX = (float(x) + 0.5f) / float(size.x) * 2.0f - 1.0f;
        const float ndcY = (float(y) + 0.5f) / float(size.y) * 2.0f - 1.0f;

        // Reconstruct view-space position from depth
        tsd::math::float4 viewPos;
        viewPos.x = ndcX * camera.invProjectionMatrix[0][0];
        viewPos.y = ndcY * camera.invProjectionMatrix[1][1];
        viewPos.z = -1.0f; // View space z is negative
        viewPos.w = 1.0f;

        // Apply depth scaling - linearize depth
        const float linearDepth = (2.0f * camera.nearPlane * camera.farPlane)
            / (camera.farPlane + camera.nearPlane
                - depth * (camera.farPlane - camera.nearPlane));
        viewPos.z = -linearDepth;
        viewPos.x *= linearDepth / camera.nearPlane;
        viewPos.y *= linearDepth / camera.nearPlane;

        // Estimate normal from neighboring depth values (simple finite
        // difference)
        tsd::math::float3 normal;

        // Sample neighboring depths for normal estimation
        const float dDepthX =
            (x < size.x - 1) ? bufs.depth[i + 1] - depth : 0.0f;
        const float dDepthY =
            (y < size.y - 1) ? bufs.depth[i + size.x] - depth : 0.0f;

        // Convert depth gradients to view-space normal (simplified)
        normal.x = dDepthX * 100.0f; // Scale factor
        normal.y = dDepthY * 100.0f;
        normal.z = 1.0f;
        normal = tsd::math::normalize(normal);

        float occlusion = 0.0f;
        int validSamples = 0;

        // Sample hemisphere around the pixel in view space
        for (int s = 0; s < sampleCount; ++s) {
          const int kernelIndex = s % kernelSize;

          // Get sample vector from kernel
          tsd::math::float3 sampleVec;
          sampleVec.x = kernel[kernelIndex * 3 + 0];
          sampleVec.y = kernel[kernelIndex * 3 + 1];
          sampleVec.z = kernel[kernelIndex * 3 + 2];

          // Orient sample vector based on surface normal
          if (tsd::math::dot(sampleVec, normal) < 0.0f)
            sampleVec = -sampleVec;

          // Calculate sample position in view space
          tsd::math::float3 samplePos =
              tsd::math::float3(viewPos.x, viewPos.y, viewPos.z)
              + sampleVec * radius;

          // Project sample position back to screen space
          tsd::math::float4 projectedPos = tsd::math::mul(
              camera.projectionMatrix, tsd::math::float4(samplePos, 1.0f));
          projectedPos /= projectedPos.w;

          // Convert to screen coordinates
          const int sampleX =
              int((projectedPos.x * 0.5f + 0.5f) * float(size.x));
          const int sampleY =
              int((projectedPos.y * 0.5f + 0.5f) * float(size.y));

          // Check bounds
          if (sampleX < 0 || sampleX >= int(size.x) || sampleY < 0
              || sampleY >= int(size.y)) {
            continue;
          }

          // Sample depth at projected position
          const float sampleDepth = bufs.depth[sampleY * size.x + sampleX];

          // Convert sampled depth to view space for comparison
          const float sampleLinearDepth =
              (2.0f * camera.nearPlane * camera.farPlane)
              / (camera.farPlane + camera.nearPlane
                  - sampleDepth * (camera.farPlane - camera.nearPlane));

          // Check if sample is occluded
          const float depthDiff = -sampleLinearDepth
              - samplePos.z; // Both should be negative in view space

          if (depthDiff > bias) {
            // Sample depth is closer than our test point - occlusion
            const float rangeCheck =
                (std::abs(depthDiff) < radius) ? 1.0f : 0.0f;
            occlusion += rangeCheck;
          }

          validSamples++;
        }

        aoBuffer[i] =
            validSamples > 0 ? 1.0f - (occlusion / float(validSamples)) : 1.0f;
      });
}

void computeAOBlur(float *aoBuffer,
    float *blurBuffer,
    int blurRadius,
    tsd::math::uint2 size,
    detail::ComputeStream stream)
{
  detail::parallel_for(
      stream, 0u, uint32_t(size.x * size.y), [=] DEVICE_FCN(uint32_t i) {
        const uint32_t y = i / size.x;
        const uint32_t x = i % size.x;

        float sum = 0.0f;
        int count = 0;

        for (int dy = -blurRadius; dy <= blurRadius; ++dy) {
          for (int dx = -blurRadius; dx <= blurRadius; ++dx) {
            const int sampleX = static_cast<int>(x) + dx;
            const int sampleY = static_cast<int>(y) + dy;

            if (sampleX >= 0 && sampleX < static_cast<int>(x) && sampleY >= 0
                && sampleY < static_cast<int>(y)) {
              sum += aoBuffer[sampleY * x + sampleX];
              count++;
            }
          }
        }

        blurBuffer[i] = count > 0 ? sum / count : 1.0f;
      });
}

void computeSSAO(RenderBuffers &bufs,
    tsd::math::uint2 size,
    float *aoBuffer,
    float *blurBuffer,
    float intensity)
{
  detail::parallel_for(
      bufs.stream, 0u, uint32_t(size.x * size.y), [=] DEVICE_FCN(uint32_t i) {
        // Get AO factor (blurred)
        const float aoFactor = blurBuffer[i];

        // Apply intensity
        const float finalAO = 1.0f - (1.0f - aoFactor) * intensity;

        // Get current color
        const uint32_t color = bufs.color[i];

        // Extract RGB components
        const uint8_t r = (color >> 24) & 0xFF;
        const uint8_t g = (color >> 16) & 0xFF;
        const uint8_t b = (color >> 8) & 0xFF;
        const uint8_t a = color & 0xFF;

        // Apply AO
        const uint8_t newR = static_cast<uint8_t>(r * finalAO);
        const uint8_t newG = static_cast<uint8_t>(g * finalAO);
        const uint8_t newB = static_cast<uint8_t>(b * finalAO);

        // Pack back to uint32_t
        bufs.color[i] = (newR << 24) | (newG << 16) | (newB << 8) | a;
      });
}

// SSAOPass definitions ///////////////////////////////////////////////////////

SSAOPass::SSAOPass() = default;

SSAOPass::~SSAOPass()
{
  if (m_aoBuffer) {
    detail::free(m_aoBuffer);
    m_aoBuffer = nullptr;
  }
  if (m_blurBuffer) {
    detail::free(m_blurBuffer);
    m_blurBuffer = nullptr;
  }
  if (m_kernel) {
    detail::free(m_kernel);
    m_kernel = nullptr;
  }
  if (m_noise) {
    detail::free(m_noise);
    m_noise = nullptr;
  }
}

void SSAOPass::setRadius(float radius)
{
  m_radius = std::max(0.01f, radius);
}

void SSAOPass::setBias(float bias)
{
  m_bias = std::max(0.0f, bias);
}

void SSAOPass::setIntensity(float intensity)
{
  m_intensity = std::max(0.0f, intensity);
}

void SSAOPass::setSampleCount(int samples)
{
  m_sampleCount = std::clamp(samples, 1, 256);
  m_initialized = false; // Need to regenerate kernel
}

void SSAOPass::setKernelSize(int size)
{
  m_kernelSize = std::clamp(size, 1, 256);
  m_initialized = false; // Need to regenerate kernel
}

void SSAOPass::setNoiseSize(int size)
{
  m_noiseSize = std::clamp(size, 1, 16);
  m_initialized = false; // Need to regenerate noise
}

void SSAOPass::setCameraParameters(const tsd::math::float3 &position,
    const tsd::math::float3 &lookDirection,
    const tsd::math::float3 &up,
    float fovY,
    float aspectRatio,
    float nearPlane,
    float farPlane)
{
  m_camera.cameraPosition = position;
  m_camera.cameraLookDirection = lookDirection;
  m_camera.cameraUp = up;
  m_camera.fovY = fovY;
  m_camera.aspectRatio = aspectRatio;
  m_camera.nearPlane = nearPlane;
  m_camera.farPlane = farPlane;

  // Build view and projection matrices from camera vectors
  m_camera.viewMatrix = buildViewMatrix(position, lookDirection, up);
  m_camera.projectionMatrix =
      buildProjectionMatrix(fovY, aspectRatio, nearPlane, farPlane);

  // Calculate inverse projection matrix for depth reconstruction
  m_camera.invProjectionMatrix = tsd::math::inverse(m_camera.projectionMatrix);
}

float SSAOPass::getRadius() const
{
  return m_radius;
}

float SSAOPass::getBias() const
{
  return m_bias;
}

float SSAOPass::getIntensity() const
{
  return m_intensity;
}

int SSAOPass::getSampleCount() const
{
  return m_sampleCount;
}

void SSAOPass::render(RenderBuffers &b, int stageId)
{
  if (!b.depth)
    return; // Cannot do SSAO without depth buffer

  if (!m_initialized) {
    updateSize();
    initializeKernel();
    initializeNoise();
    m_initialized = true;
  }

  generateAOBuffer(b);
  blurAOBuffer(b);
  applyAOToColor(b);
}

void SSAOPass::updateSize()
{
  const auto size = getDimensions();
  const size_t totalPixels = size_t(size.x) * size_t(size.y);

  if (m_aoBuffer)
    detail::free(m_aoBuffer);
  if (m_blurBuffer)
    detail::free(m_blurBuffer);

  m_aoBuffer = detail::allocate<float>(totalPixels);
  m_blurBuffer = detail::allocate<float>(totalPixels);
}

void SSAOPass::initializeKernel()
{
  if (m_kernel)
    detail::free(m_kernel);

  m_kernel = detail::allocate<float>(m_kernelSize * 3); // 3 floats per vec3

  std::random_device rd;
  std::mt19937 gen(rd());
  std::uniform_real_distribution<float> dis(0.0f, 1.0f);

  // Generate random hemisphere samples
  for (int i = 0; i < m_kernelSize; ++i) {
    float x = dis(gen) * 2.0f - 1.0f; // x: [-1, 1]
    float y = dis(gen) * 2.0f - 1.0f; // y: [-1, 1]
    float z = dis(gen); // z: [0, 1] (hemisphere)

    // Normalize
    float length = std::sqrt(x * x + y * y + z * z);
    x /= length;
    y /= length;
    z /= length;

    // Scale by random factor with bias toward center
    float scale = static_cast<float>(i) / static_cast<float>(m_kernelSize);
    scale = 0.1f + scale * scale * 0.9f; // Lerp from 0.1 to 1.0
    x *= scale;
    y *= scale;
    z *= scale;

    m_kernel[i * 3 + 0] = x;
    m_kernel[i * 3 + 1] = y;
    m_kernel[i * 3 + 2] = z;
  }
}

void SSAOPass::initializeNoise()
{
  if (m_noise)
    detail::free(m_noise);

  const int noisePixels = m_noiseSize * m_noiseSize;
  m_noise = detail::allocate<float>(noisePixels * 3); // 3 floats per vec3

  std::random_device rd;
  std::mt19937 gen(rd());
  std::uniform_real_distribution<float> dis(0.0f, 1.0f);

  // Generate random rotation vectors
  for (int i = 0; i < noisePixels; ++i) {
    m_noise[i * 3 + 0] = dis(gen) * 2.0f - 1.0f; // x: [-1, 1]
    m_noise[i * 3 + 1] = dis(gen) * 2.0f - 1.0f; // y: [-1, 1]
    m_noise[i * 3 + 2] = 0.0f; // z: 0 (tangent space)
  }
}

void SSAOPass::generateAOBuffer(RenderBuffers &b)
{
  computeAO(b,
      m_camera,
      getDimensions(),
      m_aoBuffer,
      m_kernelSize,
      m_sampleCount,
      m_kernel,
      m_radius,
      m_bias);
}

void SSAOPass::blurAOBuffer(RenderBuffers &b)
{
  computeAOBlur(m_aoBuffer, m_blurBuffer, 2, getDimensions(), b.stream);
}

void SSAOPass::applyAOToColor(RenderBuffers &b)
{
  computeSSAO(b, getDimensions(), m_aoBuffer, m_blurBuffer, m_intensity);
}

} // namespace tsd::rendering