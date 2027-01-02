#include "Model/MMDModel.h"
#include "Model/PMXFile.h"
#include <algorithm>
#include <cstdint>
#include <glm/detail/qualifier.hpp>
#include <glm/ext/vector_float3.hpp>
#include <iomanip>
#include <sstream>
#include <string>

namespace mase {

std::string PathNormalize(const std::string &path) {
  std::string res = path;
#if _WIN32
  std::replace(res.begin(), res.end(), '/', '\\');
#else
  std::replace(res.begin(), res.end(), '\\', '/');
#endif
  return res;
}

std::string PathCombine(const std::string &a, const std::string &b) {
  if (a.empty())
    return b;
  if (b.empty())
    return a;

  std::string result = a;
  bool a_has_sep = (result.back() == '/' || result.back() == '\\');
  bool b_has_sep = (b.front() == '/' || b.front() == '\\');

  if (!a_has_sep) {
    result.push_back('/');
    if (b_has_sep) {
      result.append(b, 1, std::string::npos);
      return result;
    }
  } else if (b_has_sep) {
    result.append(b, 1, std::string::npos);
    return result;
  }

  result.append(b);
  return result;
}

std::string PathGetDirectoryName(const std::string &path) {
  auto pos = path.find_last_of("/\\");
  if (pos == std::string::npos)
    return "";
  return path.substr(0, pos);
}

bool MMDModel::Load(const std::string &path, const std::string &mmdDataDir) {
  PMXFile pmx;
  if (!ReadPMXFile(pmx, path.c_str()))
    return false;

  std::string pmxDir = PathGetDirectoryName(path);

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

  std::vector<std::string> texturePaths;
  texturePaths.reserve(pmx.m_textures.size());
  for (size_t i = 0; i < pmx.m_textures.size(); i++) {
    std::string s;
    s = PathCombine(pmxDir, pmx.m_textures[i].m_textureName);
    texturePaths.push_back(s);
  }

  m_materials.reserve(pmx.m_materials.size());
  m_subMeshes.reserve(pmx.m_materials.size());

  uint32_t beginIndex = 0;

  for (const auto &pmxMat : pmx.m_materials) {
    MMDMaterial mat;
    mat.m_diffuse = pmxMat.m_diffuse;
    mat.m_specular = pmxMat.m_specular;
    mat.m_specularPower = pmxMat.m_specularPower;
    mat.m_ambient = pmxMat.m_ambient;
    mat.m_spTextureMode = MMDMaterial::SphereTextureMode::None;
    mat.m_bothFace =
        !!((uint8_t)pmxMat.m_drawMode & (uint8_t)PMXDrawModeFlags::BothFace);
    mat.m_edgeFlag =
        ((uint8_t)pmxMat.m_drawMode & (uint8_t)PMXDrawModeFlags::DrawEdge) == 0
            ? 0
            : 1;
    mat.m_groundShadow = !!((uint8_t)pmxMat.m_drawMode &
                            (uint8_t)PMXDrawModeFlags::GroundShadow);
    mat.m_shadowCaster = !!((uint8_t)pmxMat.m_drawMode &
                            (uint8_t)PMXDrawModeFlags::CastSelfShadow);
    mat.m_shadowReceiver = !!((uint8_t)pmxMat.m_drawMode &
                              (uint8_t)PMXDrawModeFlags::ReceiveSelfShadow);
    mat.m_edgeColor = pmxMat.m_edgeColor;
    mat.m_edgeSize = pmxMat.m_edgeSize;

    if (pmxMat.m_textureIndex != -1) {
      mat.m_texture = PathNormalize(texturePaths[pmxMat.m_textureIndex]);
    }

    if (pmxMat.m_toonTextureIndex != -1) {
      if (pmxMat.m_toonMode == PMXToonMode::Common) {
        std::stringstream ss;
        ss << "toon" << std::setfill('0') << std::setw(2)
           << pmxMat.m_toonTextureIndex + 1 << ".bmp";
        mat.m_toonTexture = PathCombine(mmdDataDir, ss.str());
      } else {
        mat.m_toonTexture =
            PathNormalize(texturePaths[pmxMat.m_toonTextureIndex]);
      }
    }

    if (pmxMat.m_sphereTextureIndex != -1) {
      if (pmxMat.m_sphereMode == PMXSphereMode::None) {
        mat.m_spTextureMode = MMDMaterial::SphereTextureMode::None;
      }
      if (pmxMat.m_sphereMode == PMXSphereMode::Add) {
        mat.m_spTextureMode = MMDMaterial::SphereTextureMode::Add;
      }
      if (pmxMat.m_sphereMode == PMXSphereMode::Mul) {
        mat.m_spTextureMode = MMDMaterial::SphereTextureMode::Mul;
      }

      mat.m_spTexture =
          PathNormalize(texturePaths[pmxMat.m_sphereTextureIndex]);
    }

    m_materials.push_back(std::move(mat));

    MMDSubMesh subMesh;
    subMesh.m_beginIndex = beginIndex;
    subMesh.m_vertexCount = pmxMat.m_numFaceVertices;
    subMesh.m_materialId = (int)(m_materials.size() - 1);

    m_subMeshes.push_back(std::move(subMesh));

    beginIndex += pmxMat.m_numFaceVertices;
  }

  return true;
}

} // namespace mase
