#if defined(ESP8266)
  #include <ESP8266WiFi.h>
#else
  #include <WiFi.h>
#endif
#include <algorithm>
#include <memory>

#include "core/sweep.h"

#include "scan.h"
#include "arp.h"
#include "config.h"

// The pacing (one request every ARP_REQUEST_GAP_MS, each answer looked for
// until ARP_REPLY_WAIT_MS after its request) is core::PacedSweep. Requests
// must not be sent in bursts: see docs/platform-notes.md.

namespace {

struct ScanJob {
  core::PacedSweep sweep;
  IPAddress base;       // the ESP's own address; only the last octet varies
  String stopAtMac;     // upper case, or "" for a full scan
  ScanDone onDone;
  std::vector<ScanEntry> found;
  bool matched = false;
  ScanEntry match;

  ScanJob(int startOctet, int endOctet, const IPAddress &self, const String &mac, ScanDone done)
      : sweep(startOctet, endOctet, self[3], ARP_REQUEST_GAP_MS, ARP_REPLY_WAIT_MS),
        base(self), stopAtMac(mac), onDone(done) {}

  IPAddress address(int octet) const { return IPAddress(base[0], base[1], base[2], octet); }
};

std::unique_ptr<ScanJob> job;
std::vector<ScanEntry> lastResults;

}  // namespace

bool startScan(int startOctet, int endOctet, const String &stopAtMac, ScanDone onDone) {
  if (job) return false;
  String mac = stopAtMac;
  mac.toUpperCase();
  job.reset(new ScanJob(startOctet, endOctet, WiFi.localIP(), mac, onDone));
  return true;
}

bool scanRunning() {
  return (bool)job;
}

unsigned long scanSeconds(int startOctet, int endOctet) {
  core::PacedSweep sweep(startOctet, endOctet, -1, ARP_REQUEST_GAP_MS, ARP_REPLY_WAIT_MS);
  return (sweep.expectedDurationMs() + 999) / 1000;
}

void handleScan() {
  if (!job) return;
  unsigned long now = millis();

  int octet = job->sweep.nextRequest(now);
  if (octet >= 0) arpSendRequest(job->address(octet));

  for (int waitingOctet : job->sweep.awaiting(now)) {
    ScanEntry entry;
    entry.ip = job->address(waitingOctet);
    if (!arpLookup(entry.ip, entry.mac)) continue;
    job->sweep.answered(waitingOctet);
    job->found.push_back(entry);

    String upperMac = entry.mac;
    upperMac.toUpperCase();
    if (job->stopAtMac != "" && upperMac == job->stopAtMac) {
      job->matched = true;
      job->match = entry;
      job->sweep.stop();
      break;
    }
  }

  if (!job->sweep.finished()) return;

  // Take the job out before calling back, so the callback may start another.
  std::unique_ptr<ScanJob> done = std::move(job);
  std::sort(done->found.begin(), done->found.end(),
            [](const ScanEntry &a, const ScanEntry &b) { return a.ip[3] < b.ip[3]; });
  if (done->stopAtMac == "") lastResults = done->found;
  if (done->onDone) done->onDone(done->found, done->matched ? &done->match : nullptr);
}

const std::vector<ScanEntry> &lastScan() {
  return lastResults;
}
