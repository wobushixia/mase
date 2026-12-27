#ifndef MMDMODEL_H
#define MMDMODEL_H

#include <cstddef>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <string>
#include <vector>
namespace mase {

class MMDModel {
private:
  size_t m_indexElementSize;
  size_t m_indexCount;

  std::vector<glm::vec3> m_positions;
  std::vector<glm::vec3> m_normals;
  std::vector<glm::vec2> m_uvs;
  std::vector<uint8_t> m_indices;

public:
  bool Load(const std::string &path);

  std::vector<glm::vec3> GetPositions() { return m_positions; };
  std::vector<glm::vec3> GetNormals() { return m_normals; };
  std::vector<glm::vec2> GetUVs() { return m_uvs; };
  size_t GetIndexElementSize() const { return m_indexElementSize; }
  size_t GetIndexCount() const { return m_indexCount; }
  const void *GetIndices() const { return &m_indices[0]; }
};

} // namespace mase

#endif //! MMDMODEL_H
