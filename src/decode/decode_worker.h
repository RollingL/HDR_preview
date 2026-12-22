#pragma once
#include <QString>

namespace hdr {

// Command line switch that turns the executable into a decode worker.
inline constexpr char DecodeWorkerSwitch[] = "--decode-worker";

// Entry point of the worker process, which decodes one image and ends. It talks
// to DecodeClient through one-line JSON messages on stdin/stdout. The path comes
// that way too, so that a worker can be started before anybody knows it:
//   client -> {"path":"<file>"}
//   worker -> {"type":"header","width":..,"height":..,"channels":..,"format":..,"pixelType":..}
//   client -> {"key":"<shared memory key>"}
//   worker -> {"type":"progress","rows":..}  (repeated)
//   worker -> {"type":"done"}  or  {"type":"error","code":..,"message":..}
int runDecodeWorker();

} // namespace hdr
