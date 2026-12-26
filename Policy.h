#pragma once
#include <cstdint>
struct Policy {
 virtual int choose(unsigned ms, const int *cost, const int *rank) = 0;
 virtual void observe(const int *,int) {}
 virtual bool accelerated() const {return false;}
 virtual ~Policy()=default;
};
Policy *makeStock();
Policy *makeV1();
Policy *makeV2();
Policy *makeV3();

Policy *makeRA();
