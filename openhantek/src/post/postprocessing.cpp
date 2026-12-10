#include "postprocessing.h"
#include "hantekdso/hantekdsocontrol.h"

PostProcessing::PostProcessing(unsigned channelCount) : channelCount(channelCount) {
    qRegisterMetaType<std::shared_ptr<PPresult>>();
    qRegisterMetaType<const DSOsamples *>();
}

void PostProcessing::registerProcessor(Processor *processor) { processors.push_back(processor); }

void PostProcessing::convertData(const DSOsamples *source, PPresult *destination) {
    QReadLocker locker(&source->lock);

    for (ChannelID channel = 0; channel < source->data.size(); ++channel) {
        const std::vector<double> &rawChannelData = source->data.at(channel);

        if (rawChannelData.empty()) { continue; }

        DataChannel *const channelData = destination->modifyData(channel);
        channelData->voltage.interval = 1.0 / source->samplerate;
        channelData->voltage.sample = rawChannelData;
    }
}

void PostProcessing::input(const DSOsamples *data) {
    process(data, true);
}

void PostProcessing::redisplay(const DSOsamples *data) {
    process(data, false);
}

void PostProcessing::process(const DSOsamples *data, bool runExporters) {
    currentData.reset(new PPresult(channelCount));
    convertData(data, currentData.get());
    for (Processor *p : processors) {
        if (!runExporters && p->isExporter()) continue;
        p->process(currentData.get());
    }
    std::shared_ptr<PPresult> res = std::move(currentData);
    emit processingFinished(res);
}
