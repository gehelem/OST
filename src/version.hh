#pragma once

#include <string>

// Anonymous namespace: each .so that #include's version.cc needs its own
// private copy of GIT_SHA1 etc. - external linkage here would export the
// same symbol name from every one, and the dynamic linker would collapse
// them into a single process-wide value instead of per-module metadata.
namespace {
  struct Version
  {
    static const std::string GIT_SHA1;
    static const std::string GIT_DATE;
    static const std::string GIT_COMMIT_SUBJECT;
    static const std::string GIT_TAG;
  };
}

