#ifndef FILE_H
#define FILE_H

#include <cstdint>
#include <cstdio>
#include <string>

namespace mase {

class File {

public:
  File();
  ~File();

  FILE *GetFilePointer() { return m_fp; }
  int64_t GetFileSize() { return m_fileSize; }

  bool OpenFile(const std::string &file_path, const char *mode);
  bool OpenText(const std::string &file_path);
  bool OpenBinary(const std::string &file_path);

  bool ReadAll(std::string *buffer);
  template <typename T> bool Read(T *buffer, size_t num) {
    if (buffer == nullptr)
      return false;

    if (!isOpen())
      return false;

    if (fread(buffer, sizeof(T), num, m_fp) != num)
      return false;

    return true;
  };

  bool isOpen() { return m_isOpen; }
  bool isBad() { return m_isBad; }
  int64_t Tell() { return (int64_t)ftell(m_fp); }

  void Close();

private:
  FILE *m_fp;
  int64_t m_fileSize;
  bool m_isOpen;
  bool m_isBad;
};

} // namespace mase

#endif // !FILE_H
