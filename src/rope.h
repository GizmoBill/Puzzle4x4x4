// COPYRIGHT (C) 2022 BILL SILVER OF NOBLEBORO ME. I GRANT YOU A NONEXCLUSIVE
// LICENSE TO DO AS YOU PLEASE WITH THE FOLLOWING SOURCE CODE AT YOUR OWN RISK,
// AS LONG AS YOU INCLUDE THIS COPYRIGHT NOTICE IN COPIES OR DERIVED WORKS MADE
// FROM PORTIONS OR THE ENTIRETY OF THE CODE.

// ********************************************************
// *                                                      *
// *  Infrastructure for Using Multiple Parallel Threads  *
// *                                                      *
// ********************************************************

// A Rope is a set of one or more intertwined parallel execution threads that
// cooperate to compute a result. ("intertwined" is a rope metaphore, not a
// technical term). The computation is partitioned into N autonomous,
// independent steps, each given an iteration index from 0 to N-1.
//
// The client of a Rope provides a class as template parameter T, an object of
// type T, a member function pointer to an iteration function, N, and the number
// of threads to use C. Optionally provided are member function pointers to
// functions to call at the start and end of each threads execution.
//
// In one use case, using the run method, the Rope creates C-1 threads to add to
// the client's thread, and all threads participate in the computation. In
// another use case, using the start and finish methods, the Rope creates C
// threads to do the computation, and returns to the client thread immediatly.
// The client calls finish to wait for completion. Typically the client thread
// is used to monitor and report progress, so as to avoid burdening the other
// threads with that task. The monitoring and reporting can be done at low
// frequency (e.g. 1 Hz), so it adds negligable overhead.

// The Rope calls the iteration function repeatedly for each thread,
// giving each call a unique iteration index, until all N steps are complete.
// The call order is unspecified and will vary from run to run. The iteration
// function must manage race conditions. Throws in the iteration function are
// caught and rethrown to the client thread.
//
// The optional startFunction is called once for each thread before any
// iterations. The optional endFunction is called once for each thread after all
// iterations, unless an exception is thrown. startFunction and endFunction are
// executed on the threads for parallel execution.

#ifndef __rope__
#define __rope__

#include <thread>
#include <exception>
#include <vector>
#include <atomic>
#include <format>

template<class T>
class Rope
{
public:
  Rope(T* object, void (T::*iterFunction)(int, int), void (T::*startFunction)(int) = nullptr,
       void (T::*endFunction)(int) = nullptr)
    : object_(object), iterFunction_(iterFunction), startFunction_(startFunction),
      endFunction_(endFunction), iterations_(0), iterationsComplete_(0)
  { }

  // Run all iterations in parallel on threadCount threads, including the
  // caller's thread. Return when all iterations are complete. If any
  // executes an uncaught throw, rethrow on the caller's thread when all
  // iterations are complete. If threadCount is 0, use the number of virtual
  // processors.
  void run(int iterations, int threadCount = 0);

  // Start running all iterations in parallel on threadCount threads, returning
  // immediatly. If threadCount is 0, use the number of virtual processors.
  void start(int iterations, int threadCount = 0);

  // After a call to start, wait for all iterations to complete. Rethrow any
  // uncaught throw that occurred on the parallel threads. Throw if no start was
  // called first.
  void finish();

  int iterations() const { return iterations_; }
  int iterationsComplete() const { return iterationsComplete_; }

  // Return true if all threads are done, or if run or start hasn't been called.
  // Always true after run returns.
  bool done() const { return iterationsComplete_ == iterations_; }

private:
  T* object_;
  void (T::*iterFunction_)(int, int);
  void (T::*startFunction_)(int);
  void (T::*endFunction_)(int);

  std::atomic<int> index_;
  int iterations_;
  std::atomic<int> iterationsComplete_;

  std::exception_ptr caughtException;

  std::vector<std::thread> threads_;

  void loop_(int threadIndex);

  void init_(int iterations, int& threadCount);

  void doStart_(int threadIndex)
  {
    if (startFunction_)
      (object_->*startFunction_)(threadIndex);
  }

  void doEnd_(int threadIndex)
  {
    if (endFunction_)
      (object_->*endFunction_)(threadIndex);
  }
};

template<class T>
void Rope<T>::init_(int iterations, int& threadCount)
{
  if ((unsigned int)threadCount > 32)
    throw std::runtime_error(std::format("threadCount {} is invalid", threadCount));

  if (threadCount == 0)
    threadCount = std::thread::hardware_concurrency();

  iterations_ = iterations;
  iterationsComplete_ = 0;
  index_ = 0;
  caughtException = std::exception_ptr();
}

template<class T>
void Rope<T>::run(int iterations, int threadCount)
{
  init_(iterations, threadCount);

  if (threadCount == 1)
  {
    doStart_(0);
    for (int i = 0; i < iterations; ++i, ++iterationsComplete_)
      (object_->*iterFunction_)(i, 0);
    doEnd_(0);
  }
  else
  {
    threads_.resize(threadCount - 1);
    for (int i = 1; i < threadCount; ++i)
      threads_[i - 1] = std::thread(&Rope::loop_, this, i);
    loop_(0);

    finish();
  }
}

template<class T>
void Rope<T>::start(int iterations, int threadCount)
{
  init_(iterations, threadCount);

  threads_.resize(threadCount);
  for (int i = 0; i < threadCount; ++i)
    threads_[i] = std::thread(&Rope::loop_, this, i);
}

template<class T>
void Rope<T>::finish()
{
  if (threads_.size() == 0)
    throw std::runtime_error("Rope::finish called without start");

  for (std::thread& thread : threads_)
    thread.join();
  threads_.clear();

  if (caughtException)
    std::rethrow_exception(caughtException);
}

template<class T>
void Rope<T>::loop_(int threadIndex)
{
  try
  {
    doStart_(threadIndex);
    while (true)
    {
      int i = index_++;
      if (i < iterations_)
        (object_->*iterFunction_)(i, threadIndex);
      else
        break;

      ++iterationsComplete_;
    }
    doEnd_(threadIndex);
  }
  catch (...)
  {
    caughtException = std::current_exception();
  }
}

#endif
