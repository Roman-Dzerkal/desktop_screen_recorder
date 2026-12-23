// Measurements and a test app for the acceptance tests, which record the
// real screen.
#ifndef DESKTOP_SCREEN_RECORDER_MACOS_TEST_ACCEPTANCE_UTILS_H_
#define DESKTOP_SCREEN_RECORDER_MACOS_TEST_ACCEPTANCE_UTILS_H_

#include <libproc.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <sys/resource.h>
#include <unistd.h>

#include <cstdlib>
#include <cstring>
#include <vector>

namespace desktop_screen_recorder {
namespace test {

// CPU time of this process (all threads), in seconds.
inline double CpuSeconds() {
  rusage usage{};
  getrusage(RUSAGE_SELF, &usage);
  return usage.ru_utime.tv_sec + usage.ru_stime.tv_sec +
         (usage.ru_utime.tv_usec + usage.ru_stime.tv_usec) / 1e6;
}

inline double HostSeconds(uint64_t host_time) {
  static const mach_timebase_info_data_t timebase = [] {
    mach_timebase_info_data_t t;
    mach_timebase_info(&t);
    return t;
  }();
  return static_cast<double>(host_time) * timebase.numer / timebase.denom / 1e9;
}

// CPU time of all processes named |name|, in seconds. VideoToolbox encodes in
// VTEncoderXPCService: without it the software encoder looks free.
inline double ProcessCpuSeconds(const char* name) {
  std::vector<pid_t> pids(4096);
  const int count = proc_listallpids(pids.data(), static_cast<int>(pids.size() * sizeof(pid_t)));
  double total = 0;
  for (int i = 0; i < count; ++i) {
    char process_name[2 * MAXCOMLEN + 1] = {};
    proc_name(pids[i], process_name, sizeof(process_name));
    if (strcmp(process_name, name) != 0) continue;
    rusage_info_v2 usage{};
    if (proc_pid_rusage(pids[i], RUSAGE_INFO_V2, reinterpret_cast<rusage_info_t*>(&usage)) == 0) {
      // In mach_absolute_time units, not nanoseconds, on Apple silicon.
      total += HostSeconds(usage.ri_user_time + usage.ri_system_time);
    }
  }
  return total;
}

// This process and the encoder service.
inline double RecordingCpuSeconds() {
  return CpuSeconds() + ProcessCpuSeconds("VTEncoderXPCService");
}

// What Activity Monitor calls "Memory": the private memory of the process.
inline double PhysFootprintMb() {
  task_vm_info_data_t info{};
  mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
  if (task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&info), &count) !=
      KERN_SUCCESS) {
    return -1;
  }
  return info.phys_footprint / 1048576.0;
}

inline int OpenFileCount() {
  const int bytes = proc_pidinfo(getpid(), PROC_PIDLISTFDS, 0, nullptr, 0);
  return bytes / static_cast<int>(sizeof(proc_fdinfo));
}

inline int ThreadCount() {
  thread_act_array_t threads;
  mach_msg_type_number_t count = 0;
  if (task_threads(mach_task_self(), &threads, &count) != KERN_SUCCESS) return -1;
  for (mach_msg_type_number_t i = 0; i < count; ++i) mach_port_deallocate(mach_task_self(), threads[i]);
  vm_deallocate(mach_task_self(), reinterpret_cast<vm_address_t>(threads),
                count * sizeof(thread_act_t));
  return static_cast<int>(count);
}

// The length of a recording, DSR_ACCEPTANCE_SECONDS (3 by default).
inline double AcceptanceSeconds() {
  const char* value = getenv("DSR_ACCEPTANCE_SECONDS");
  return value ? atof(value) : 3.0;
}

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_MACOS_TEST_ACCEPTANCE_UTILS_H_
