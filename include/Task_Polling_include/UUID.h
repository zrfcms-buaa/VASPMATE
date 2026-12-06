#pragma once
#ifndef _Task_Polling_UUID_
#define _Task_Polling_UUID_

#include <atomic>
#include <chrono>
#include <random>
#include <sstream>
#include <iomanip>
#include <mutex>
#include <thread>
using namespace std;

class UID_Generator 
{
    public:
        UID_Generator() 
        {
            random_device rd;
            mt19937_64 temp_engine(rd() ^ static_cast<uint64_t>(
                chrono::steady_clock::now().time_since_epoch().count()));
            counter.store(uniform_int_distribution<uint64_t>{}(temp_engine));
        }

        string generate() 
        {
            auto ns = chrono::duration_cast<chrono::nanoseconds>(
                chrono::high_resolution_clock::now().time_since_epoch()
            ).count() & 0x00FFFFFFFFFFFFFF;
            
            uint32_t cnt = static_cast<uint32_t>(
                counter.fetch_add(1, memory_order_relaxed)
            );
            
            thread_local mt19937_64 engine([this]{
                random_device rd;
                return rd() ^ static_cast<uint64_t>(
                    chrono::steady_clock::now().time_since_epoch().count());
            }());
            uint64_t rand_part = uniform_int_distribution<uint64_t>{}(engine);
            
            stringstream ss;
            ss << hex << setfill('0') 
            << setw(14) << ns
            << setw(16) << rand_part
            << setw(8)  << cnt;
            return ss.str();
        }

    private:
        atomic<uint64_t> counter;
};

inline string generate_UUID()
{
    static UID_Generator generator;
    return generator.generate();
}

#endif