#include "Model/MMDModel.h"
#include "Model/PMXFile.h"
#include <cstdint>
#include <glm/detail/qualifier.hpp>
#include <glm/ext/vector_float3.hpp>

namespace mase {

bool MMDModel::Load(const std::string &path) {
  PMXFile pmx;
  if (!ReadPMXFile(pmx, path.c_str()))
    return false;

  m_indexElementSize = pmx.m_header.m_vertexIndexSize;
  m_indexCount = pmx.m_faces.size() * 3;

  m_positions.reserve(pmx.m_vertices.size());
  m_normals.reserve(pmx.m_vertices.size());
  m_uvs.reserve(pmx.m_vertices.size());
  for (auto &vt : pmx.m_vertices) {
    m_positions.push_back(vt.m_position * glm::vec3(1, 1, -1));
    m_normals.push_back(vt.m_normal * glm::vec3(1, 1, -1));
    m_uvs.push_back(glm::vec2(vt.m_uv.x, 1.0f - vt.m_uv.y));
  }

  m_indices.resize(pmx.m_faces.size() * 3 * m_indexElementSize);

  switch (m_indexElementSize) {
  case 1: {
    uint8_t *indices = reinterpret_cast<uint8_t *>(m_indices.data());
    size_t idx = 0;
    for (const auto &face : pmx.m_faces) {
      for (int i = 0; i < 3; i++) {
        indices[idx++] = static_cast<uint8_t>(face.m_vertices[3 - i - 1]);
      }
    }
    break;
  }
  case 2: {
    uint16_t *indices = reinterpret_cast<uint16_t *>(m_indices.data());
    size_t idx = 0;
    for (const auto &face : pmx.m_faces) {
      for (int i = 0; i < 3; i++) {
        indices[idx++] = static_cast<uint16_t>(face.m_vertices[3 - i - 1]);
      }
    }
    break;
  }
  case 4: {
    uint32_t *indices = reinterpret_cast<uint32_t *>(m_indices.data());
    size_t idx = 0;
    for (const auto &face : pmx.m_faces) {
      for (int i = 0; i < 3; i++) {
        indices[idx++] = static_cast<uint32_t>(face.m_vertices[3 - i - 1]);
      }
    }
    break;
  }
  default:
    return false;
  }

  return true;
}

} // namespace mase
