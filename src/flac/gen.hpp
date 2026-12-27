
#pragma once

#include "api.hpp"

namespace ScarfSparrow::Flac
{
  class Source
  {
  public:
    virtual void give(SampleU32* samples, std::size_t count, std::size_t pos, unsigned channel) = 0;
    virtual void streamPrepare(StreamInfo& info);
    /**
     * @note If a frame comes back with zero `block_size`,
     *   the generator will assume end of audio stream.
     */
    virtual void framePrepare(FrameInfo& frame);
  };
  struct Generator : public Transcoder
  {
    Source *src_ptr = nullptr;
    std::size_t meta_padding = 768;
  };

  /**
   * @brief Generate some bytes of a FLAC stream.
   * @param[out] ptr buffer to store next output bytes
   * @param len length of buffer in bytes
   * @return number of bytes generated, or zero on failure or end of stream
   */
  std::size_t generate(Generator& gen, unsigned char* ptr, std::size_t len);
}
