#pragma once

#include "post/processor.h"

class ExporterRegistry;

class ExporterProcessor : public Processor {
  public:
    ExporterProcessor(ExporterRegistry *registry);
    virtual void process(PPresult *) override;
    bool isExporter() const override { return true; }
private:
    ExporterRegistry* registry;
};
