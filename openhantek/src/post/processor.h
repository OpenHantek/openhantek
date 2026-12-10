#pragma once

#include "ppresult.h"

class Processor {
  public:
    virtual void process(PPresult *) = 0;
    /// Exporters must not be re-fed when the same samples are reprocessed for display.
    virtual bool isExporter() const { return false; }
};
