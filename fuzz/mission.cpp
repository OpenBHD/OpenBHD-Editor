#include "../src/document.hpp"
#include <stdexcept>
extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  if (!size)
    return 0;
  std::vector<uint8_t> bytes(616 + 176 + 20096 + 16);
  bytes[0] = 'B';
  bytes[1] = 'M';
  bytes[2] = 'S';
  bytes[3] = 17;
  bytes[172] = 1;
  bytes[616] = 113;
  bytes[617] = 23;
  if (data[0] & 1)
    bytes.assign(data + 1, data + size);
  else
    for (size_t i = 1; i + 2 < size; i += 3)
      bytes[(data[i] * 256 + data[i + 1]) % bytes.size()] = data[i + 2];
  editor::Document d;
  try {
    d.loadBytes(bytes);
    d.starts();
    d.title();
    if (d.events())
      d.eventData(0);
    if (d.areas())
      d.area(0);
    if (!d.objects().empty()) {
      d.duplicate(0);
      d.undo();
      if (d.bytes() != bytes)
        std::abort();
    }
  } catch (const std::runtime_error &) {
  }
  return 0;
}
