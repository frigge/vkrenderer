#ifndef IMG_IO_H
#define IMG_IO_H

#include <glm/glm.hpp>
#include <string>
#include <vector>

void writeImage(const std::string &       filename,
                const std::vector<float> &img,
                uint32_t                  w,
                uint32_t                  h);
void writeImage(const std::string &          filename,
                const std::vector<uint32_t> &img,
                uint32_t                     w,
                uint32_t                     h);

#endif  // IMG_IO_H
