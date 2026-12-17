#pragma once
#include "association-tracker.h"
#include <memory>
namespace sweetspot {
class LocalVaaa {
    struct Radio;
    std::vector<std::unique_ptr<Radio>> radios;
    std::string prefix;
public:
    LocalVaaa(AssociationTracker&,std::string,bool,bool,int64_t,bool window=false);
    ~LocalVaaa();
    void Finish();
};
}
