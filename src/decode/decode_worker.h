#pragma once
#include <QString>

namespace hdr {

// Command line switch that turns the executable into a decode worker.
inline constexpr char DecodeWorkerSwitch[] = "--decode-worker";

// Entry point of the worker process. It talks to DecodeClient through
// one-line JSON messages on stdin/stdout:
//   worker -> {"type":"header","width":..,"height":..,"channels":..,"format":..,"pixelType":..}
//   client -> {"key":"<shared memory key>"}
//   worker -> {"type":"progress","rows":..}  (repeated)
//   worker -> {"type":"done"}  or  {"type":"error","code":..,"message":..}
int runDecodeWorker(const QString &path);

} // namespace hdr
