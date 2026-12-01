// Copyright (c) 2009, 2010, 2026 Bill Silver of Nobleboro, Maine. I grant you
// a non-exclusive license to do as you please with the following source code
// at your own risk, as long as you include this copyright notice in copies or
// derived works made from porions or the entirety of the code.

// The original 2009-2010 version used C++98. Updated for C++20 in 2026.

// ***********************************************************
// *                                                         *
// *  Multi-Thread 4x4x4 Puzzle Solver, Inheritance Version  *
// *                                                         *
// ***********************************************************
//
// When compiled for Windows by Visual Studio 17.14.40, and run on two different
// Windows machines, 2019-era and 2026-era laptops, the template version is,
// oddly, a little slower than the inheritance version.
//
// When compiled for ARM/Linux by aarch64-none-linux-gnu-g++ (Arm GNU Toolchain
// 14.2.Rel1 (Build arm-14.52)) 14.2.1 20241119, and run on an 8-core
// ARM64/Linux machine, the template version is faster as expected.

#include <iostream>
#include <format>
#include <bit>
#include <vector>
#include <array>
#include <mutex>
#include <thread>

#include <timer.h>
#include <rope.h>

using namespace BillGeneral;

const std::locale Locale{"en_US.utf8"};

// ***********************
// *                     *
// *  Utility Functions  *
// *                     *
// ***********************

inline constexpr uint64_t bit(int n) { return (uint64_t)1 << n; }

// Return bit number of least significant 1, and clear that 1. Undefined if x == 0.
inline int lowOne(uint64_t& x)
{
  int n = std::countr_zero(x);
  x ^= bit(n);
  return n;
}


// *************************************************************
// *                                                           *
// *  Piece Class, Representing Zero Or More Assembled Pieces  *
// *                                                           *
// *************************************************************
//
// 4x4x4 puzzle space represented as 64-bit unsigned integer. Used to represent
// single pieces or partially assembled puzzles. Each element of the space is
// called a "cube".
class Piece
{
public:
  // Constructors
  Piece() : cubes_(0) {}
  Piece(uint64_t cubes) : cubes_(cubes) {}

  // Perform any static initializations required.
  static void Init();

  // Is specified cube occupied?
  bool Cube(int x, int y, int z) const { return (cubes_ & bit(Sc_(x, y, z))) != 0;}

  // Can we add a new piece to this one?
  bool Fits(Piece p) const { return (cubes_ & p.cubes_) == 0;}

  // Join two pieces.
  Piece Add(Piece p) const { return cubes_ | p.cubes_;}

  // Are two pieces equal?
  bool operator==(Piece p) { return cubes_ == p.cubes_;}

  // The lowest index of specified dimension containing an occupied cube,
  // 0 <= dim <= 2 corresponding to x, y, z.
  int Lo(int dim) const;

  // The highest index of specified dimension containing an occupied cube,
  // 0 <= dim <= 2 corresponding to x, y, z.
  int Hi(int dim) const;

  // Translate the occupied cubes by the signed amounts specified. Must not
  // translate beyond the 4x4x4 puzzle boundaries.
  Piece Trans(int x, int y, int z) const;

  // Rotate the occupied cubes by ang. Return result in canonical form, i.e.
  // translated to lowest possible indices. 0 <= ang < 24, corresponding to the
  // 24 possible rotations in 3-space.
  Piece Rot(int ang) const;

  // Do connectivity analysis for Puzzle::IsLive_()
  int NextEmptyConnectedVolume();

private:
  uint64_t cubes_;   // Here are the 64 bits. Bit set means cube occupied.

  // Bits specifying puzzle boundaries for each of the three dimensions
  static uint64_t loCubes_[3];
  static uint64_t hiCubes_[3];

  // Lookup table of up to 6 3D neighbors. There will be fewer than 6 for the 56
  // cubes that are on puzzle boundries. Used by Live().
  static uint64_t neighbors_[64];

  // Shift count (bit number) of cube at (x, y, z) in puzzle, 0 <= x,y,z <= 3.
  constexpr int Sc_(int x, int y, int z)  const { return x + 4 * y + 16 * z;}

  // Shift count (bit number) of cube at (x, y, z) after rotation by ang about
  // center of puzzle, 0 <= x,y,z <= 3, 0 <= ang <= 23. ang encodes the 24
  // possible rotations in 3-space. It doesn't matter how ang is encoded as long
  // as all 24 rotations are represented.
  int Rc_(int x, int y, int z, int ang) const;
};


// ********************************
// *                              *
// *  Piece Class Implementation  *
// *                              *
// ********************************

uint64_t Piece::loCubes_[3] = { 0x1111111111111111ull, 0x000F000F000F000Full, 0x000000000000FFFFull};
uint64_t Piece::hiCubes_[3] = { 0x8888888888888888ull, 0xF000F000F000F000ull, 0xFFFF000000000000ull};

uint64_t Piece::neighbors_[64];

void Piece::Init()
{
  // Initialize the neighbor table.
  for (int i = 0; i < 64; ++i)
  {
    uint64_t nbr = 0;
    uint64_t cube = bit(i);
    for (int d = 0; d < 3; ++d)
    {
      if ((cube & loCubes_[d]) == 0)
        nbr |= cube >> (1 << 2 * d);
      if ((cube & hiCubes_[d]) == 0)
        nbr |= cube << (1 << 2 * d);
    }
    neighbors_[i] = nbr;
  }
}

// Rotations are generated by permuting and negating the indices. There are 6
// permutations and three indices that can be negated or not, giving 48
// combinations. Half of these are vaild rotations and the other half are
// reflections. The valid rotations are the ones where the sum of the number of
// index pairs that are swapped and the number of indices that are negated is
// even.
int Piece::Rc_(int x, int y, int z, int ang) const
{
  int rx, ry, rz;
  
  switch (ang >> 3)   // Three even permutations
  {
  case 0:
    rx = x;
    ry = y;
    rz = z;
    break;

  case 1:
    rx = y;
    ry = z;
    rz = x;
    break;

  case 2:
    rx = z;
    ry = x;
    rz = y;
    break;
  }

  if (ang & 4)    // Swap y and z, making the permutation odd
  {
    rz ^= ry;
    ry ^= rz;
    rz ^= ry;
  }

  if (ang & 2)    // Negate x
    rx = 3 - rx;

  if (ang & 1)    // Negate y
    ry = 3 - ry;

  if ((ang ^ (ang >> 1) ^ (ang >> 2)) & 1)    // Negate z or not to make the sum even
    rz = 3 - rz;

  return Sc_(rx, ry, rz);
}

int Piece::Lo(int dim) const
{
  if (cubes_ == 0)
    return 0;

  int n = 0;
  for (uint64_t c = loCubes_[dim]; (c & cubes_) == 0; c <<= (uint64_t)/* Avoid warning*/(1 << 2 * dim), ++n);
  return n;
}

int Piece::Hi(int dim) const
{
  if (cubes_ == 0)
    return -1;

  int n = 3;
  for (uint64_t c = hiCubes_[dim]; (c & cubes_) == 0; c >>= (uint64_t)/* Avoid warning*/(1 << 2 * dim), --n);
  return n;
}

Piece Piece::Trans(int x, int y, int z) const
{
  int shift = Sc_(x, y, z);
  if (shift >= 0)
    return cubes_ <<  shift;
  else
    return cubes_ >> -shift;
}

Piece Piece::Rot(int ang) const
{
  Piece r;
  for (int z = Lo(2); z <= Hi(2); ++z)
    for (int y = Lo(1); y <= Hi(1); ++y)
      for (int x = Lo(0); x <= Hi(0); ++x)
        if (Cube(x, y, z))
          r.cubes_ |= bit(Rc_(x, y, z, ang));
  return r.Trans(-r.Lo(0), -r.Lo(1), -r.Lo(2));
}

int Piece::NextEmptyConnectedVolume()
{
  // Connectivity analysis
  uint64_t x = ~cubes_;
  uint64_t nbr = neighbors_[lowOne(x)] & x;
  x ^= nbr;
  int n = 1;
  while (nbr)
  {
    uint64_t a = neighbors_[lowOne(nbr)] & x;
    x ^= a;
    if (!x)
      return 0;
    nbr |= a;
    ++n;
  }

  cubes_ = ~x;
  return n;
}

// ***********************
// *                     *
// *  Puzzle Statistics  *
// *                     *
// ***********************
//
// This is the primary output of the puzzle solver, used to print the final report.
// Each thread has its own so that no time is wasted with semaphores. The thread
// totals are summed to a common instance when each thread is done.
struct PuzzleStats
{
  const int np;     // number of pieces in the puzzle

  // Count of partial solutions using pieces 0 - i
  std::vector<uint32_t> solutions;

  // Histogram of sizes of connected regions that resulted in dead assemblies,
  // used for statistics only.
  uint32_t deadHist[64];

  // splitData[pieceIndex][split] gives, for each piece where IsLive returns
  // true, the number of connected regions found that were live. All cases
  // where split >= Splits are combined in Splits-1.
  static constexpr int Splits = 6;
  std::vector<std::array<uint32_t, 6>> splitData;

  PuzzleStats(int numPieces);

  PuzzleStats& operator+=(const PuzzleStats&);
};

PuzzleStats::PuzzleStats(int numPieces)
  : np(numPieces), solutions(numPieces, 0), splitData(numPieces)
{
  // Zero statistics
  for (uint32_t& n : deadHist)
    n = 0;
  for (auto& split : splitData)
    split.fill(0);
}

PuzzleStats& PuzzleStats::operator+=(const PuzzleStats& ps)
{
  for (int i = 0; i < 64; ++i)
    deadHist[i] += ps.deadHist[i];
  for (int i = 0; i < np; ++i)
  {
    solutions[i] += ps.solutions[i];
    for (int s = 0; s < Splits; ++s)
      splitData[i][s] += ps.splitData[i][s];
  }
  return *this;
}

// ******************
// *                *
// *  Puzzle Class  *
// *                *
// ******************
//
// An instance of Puzzle represents a specific 4x4x4 puzzle, i.e. a set of
// pieces to be assembled, and various supporting information needed to solve
// the puzzle. The virtual base class is used to solve the puzzle, and concrete
// derived classes specify the specific types.

class Puzzle
{
public:
  void Solve(int rot, bool useLive, int printCount, bool showLiveStats, int numThreads);

protected:
  // canon is an array of Pieces is canonical form--translated to the lowest
  // (x, y, z) coordinates at any rotation. Piece 1 (i.e. the second piece) must
  // not have rotational symmetry, otherwise multiple equivalent solutions will be
  // found, taking much more time.
  Puzzle(const Piece* const canon, int numPieces);

  // Can an assembly be live if a connected region has the specified volume
  // after placing pieceIndex?
  virtual bool LiveCheck(int volume, int pieceIndex) const = 0;

  // A string identifying the puzzle.
  virtual std::string Identify () const = 0;

  // Can a piece at the specified pose be valid?
  virtual bool ValidPose(const Piece&) const { return true;}

private:
  const int numPieces_;
  const Piece* const canon_;   // Array of pieces in canonical form

  bool useLive_;               // Are we using IsLive_()?
  int printCount_;             // Number of solutions left to print.

  std::vector<Piece> poseTable_;
  std::vector<int> posesPerPiece_;

  PuzzleStats pStats_;        // Accumulated stats from all threads
  std::string output_;        // Accumulated output from all threads

  // Generate all possible translations of occupied cubes of p. The piece need
  // not be in canonical form.
  void TransGen_(Piece p);

  // Generate all possible poses (rotations and translations) of occupied cubes
  // of p. The piece need not be in canonical form. For pieces that have
  // symmetries under rotation, only distinct rotations will be generated.
  void RotGen_(Piece p);

  // Generate all poses of all pieces.
  void PoseGen_(int firstAng);

  // The first and last pieces are assumed live
  bool AssumeLive_(int piece) const { return piece == 0 || piece == numPieces_ - 1; }

  // The following speeds up the search considerably, but is otherwise not necessary.
  // IsLive_() tests a partially assembled puzzle to see if it could lead to a solution,
  // and is used to skip the exhaustive search of the remaining pieces if the partial
  // assembly is "dead". It works by doing a 3D connectivity analysis of the empty
  // cubes using 6-neighbor rules. The volume of any connected region is given to the
  // puzzle-specific virtual function LiveCheck to see if the puzzle is still live.
  // pieceIndex is the index of the piece just placed.
  bool IsLive_(Piece assembly, int pieceIndex, PuzzleStats&) const;

  //
  // Multi-thread state and actions
  //
  struct SolveState
  {
    std::vector<int> poseIndexStack;
    std::vector<Piece> assemblyStack;
    PuzzleStats pStats;
    std::string output;

    SolveState(int numPieces)
      : poseIndexStack(numPieces), assemblyStack(numPieces + 1), pStats(numPieces)
    {
      assemblyStack[numPieces] = ~(uint64_t)0;
    }
  };

  Timer timer_;                // Time since Solve was called.
  std::mutex lock_;
  std::vector<SolveState> solveStates_;
  int progressCount_;

  void SolveIteration_(int index, int threadId);
  void SolveEnd_(int threadId);

  void DisplayProgress_();

  // Each thread calls this when if finds a solution. The string is appended to
  // SolveState::output.
  std::string PrintSolution_(const int* poseIndexStack, const Piece* assemblyStack);

  // Return number of seconds since solving started.
  double ElapsedSeconds_() const { return timer_.elapsedSeconds();}
};

Puzzle::Puzzle(const Piece* const canon, int numPieces)
  : canon_(canon), numPieces_(numPieces), posesPerPiece_(numPieces), pStats_(numPieces)
{
}

void Puzzle::TransGen_(Piece p)
{
  for (int z = -p.Lo(2); z <= 3 - p.Hi(2); ++z)
    for (int y = -p.Lo(1); y <= 3 - p.Hi(1); ++y)
      for (int x = -p.Lo(0); x <= 3 - p.Hi(0); ++x)
      {
        Piece t = p.Trans(x, y, z);
        if (ValidPose(t))
          poseTable_.push_back(t);
      }
}

void Puzzle::RotGen_(Piece p)
{
  Piece rots[24];    // Hold generated rotations to check for symmetries.
  for (int ang = 0; ang < 24; ++ang)
  {
    Piece r = p.Rot(ang);
    rots[ang] = r;
    for (int i = 0; i < ang; ++i)
      if (rots[i] == r)
        goto skip;
    TransGen_(r);
  skip: ;
  }
}

void Puzzle::PoseGen_(int firstAng)
{
  // Generate all poses of all pieces. For piece 1 we only generate translations, because
  // the rotations will only produce non-distinct solutions. The iteration count would be
  // lower if we did this for piece 0, but the split among the multiple threads would be
  // too granular, so we do it for piece 1.
  for (int i = 0; i < numPieces_; ++i)
  {
    size_t currentSize = poseTable_.size();
    if (i == 1)
      TransGen_(canon_[i].Rot(firstAng));
    else
      RotGen_(canon_[i]);
    posesPerPiece_[i] = (int)(poseTable_.size() - currentSize);
  }
}

bool Puzzle::IsLive_(Piece asmbly, int pieceIndex, PuzzleStats& ps) const
{
  int split = 0;
  while (true)
  {
    int n = asmbly.NextEmptyConnectedVolume();
    if (n)
    {
      if (!LiveCheck(n, pieceIndex))
      {
        ++ps.deadHist[n];
        return false;
      }
      ++split;
    }
    else
    {
      split = std::min(split, PuzzleStats::Splits - 1);
      ++ps.splitData[pieceIndex][split];
      return true;
    }
  }
}

void Puzzle::DisplayProgress_()
{
  double t = ElapsedSeconds_();
  int n = posesPerPiece_[0];
  std::lock_guard<std::mutex> lk(lock_);
  int index = progressCount_++;
  std::cerr << std::format("{:3}/{:3} at {:4.0f} sec, {:4.0f} est complete\r",
                            index, n, t, t * n / index);
}

std::string Puzzle::PrintSolution_(const int* poseIndexStack, const Piece* assemblyStack)
{
  std::string s;

  if (printCount_ > 0)
  {
    // Show pose indicies
    s += std::format("  {}", poseIndexStack[0]);

    for (int i = 1; i < pStats_.np; ++i)
      s += std::format(".{}", poseIndexStack[i]);
    s += '\n';

    // Show puzzle solution
    for (int y = 3; y >= 0; --y)
    {
      for (int z = 0; z < 4; ++z)
      {
        for (int x = 0; x < 4; ++x)
        {
          int i;
          for (i = 0; !assemblyStack[i + 1].Cube(x, y, z); ++i);
          s += std::format("{:2X}", i);
        }
        s += "    ";
      }
      s += '\n';
    }
    s += '\n';

    --printCount_;
  }

  return s;
}

// ****************************************
// *                                      *
// *  Per-Thread Puzzle Solver Functions  *
// *                                      *
// ****************************************

void Puzzle::SolveIteration_(int pose0Index, int threadId)
{
  SolveState& ss = solveStates_[threadId];
  PuzzleStats& pStats = ss.pStats;
  const int lastPieceIndex = numPieces_ - 1;
  int* poseIndexStack = ss.poseIndexStack.data();
  Piece* assemblyStack = ss.assemblyStack.data();

  int posesThisPiece = posesPerPiece_[0];

  const Piece* poses = poseTable_.data();
  Piece asmbly = poses[pose0Index];
  ++pStats.solutions[0];
  poseIndexStack[0] = pose0Index;
  assemblyStack [0] = asmbly;

  int poseIndex = 0;
  poses += posesThisPiece;
  posesThisPiece = posesPerPiece_[1];
  int pieceIndex = 1;

  while (true)
  {
    if (asmbly.Fits(poses[poseIndex]))
    {
      Piece trial = asmbly.Add(poses[poseIndex]);
      if (!useLive_ || AssumeLive_(pieceIndex) || IsLive_(trial, pieceIndex, pStats))
      {
        // Piece fits and assembly is live
        ++pStats.solutions[pieceIndex];
        poseIndexStack[pieceIndex] = poseIndex;
        assemblyStack [pieceIndex] = asmbly;

        // Solution found?
        if (pieceIndex == lastPieceIndex)
        {
          // Solution found, display it
          ss.output += PrintSolution_(poseIndexStack, assemblyStack);

          goto pop;  // Can't be more than one pose for the final piece
        }
        else
        {
          // Solution not found yet, push state and move to next piece
          poseIndex = 0;
          asmbly = trial;
          poses += posesThisPiece;
          posesThisPiece = posesPerPiece_[++pieceIndex];
          continue;
        }
      }
    }

    // Next pose of current piece
    while (++poseIndex == posesThisPiece)
    {
pop:  // Done with current piece, pop state and move back to previous piece
      if (--pieceIndex == 0)
        goto done;
      posesThisPiece = posesPerPiece_[pieceIndex];
      poseIndex      = poseIndexStack[pieceIndex];
      asmbly         = assemblyStack [pieceIndex];
      poses         -= posesPerPiece_[pieceIndex];
    }
  }

done:
  DisplayProgress_();
}

void Puzzle::SolveEnd_(int threadIndex)
{
  std::lock_guard<std::mutex> lk(lock_);
  const PuzzleStats& ps = solveStates_[threadIndex].pStats;
  pStats_ += ps;
  output_ += solveStates_[threadIndex].output;
  std::cout << std::format("Thread {} done at {:.3f} seconds after {} steps\n",
                           threadIndex, ElapsedSeconds_(), ps.solutions[0]);
}

// *******************
// *                 *
// *  Puzzle Solver  *
// *                 *
// *******************

void Puzzle::Solve(int rot, bool useLive, int printCount, bool showLiveStats, int numThreads)
{
  std::cout << std::format("\n{}, {}live, {} threads, rotation {}\n",
                           Identify(), useLive ? "" : "no ", numThreads, rot);

  timer_.restart();

  useLive_ = useLive;
  printCount_ = printCount;
  progressCount_ = 0;

  PoseGen_(rot);

  solveStates_.clear();
  for (int i = 0; i < numThreads; ++i)
    solveStates_.emplace_back(numPieces_);

  Rope<Puzzle> rope(this, &Puzzle::SolveIteration_, nullptr, &Puzzle::SolveEnd_);
  rope.run(posesPerPiece_[0], numThreads);

  double loopTime = ElapsedSeconds_();

  std::cout << '\n' << output_;

  // Print search data
  uint64_t iterations = posesPerPiece_[0];
  for (int i = 1; i < numPieces_; ++i)
    iterations += (uint64_t)posesPerPiece_[i] * pStats_.solutions[i - 1];

  uint64_t levels = 0;
  for (int i = 0; i < numPieces_ - 1; ++i)
    levels += pStats_.solutions[i];

  std::cout << "Piece  Poses  Solutions\n";
  for (int i = 0; i < numPieces_; ++i)
    std::cout << std::format(" {:2}    {:4}  {:10}\n", i, posesPerPiece_[i], pStats_.solutions[i]);
  std::cout <<
    std::format(Locale, "{:L} levels, {:L} iterations * {:.2f} ns/iteration = {:.3f} seconds\n",
                levels, iterations, loopTime / iterations * 1e9, loopTime);

  // Live() data
  if (useLive)
  {
    uint64_t deadCount = 0;
    for (int i = 0; i < 64; ++i)
      deadCount += pStats_.deadHist[i];

    uint64_t liveCalls = deadCount;
    for (int i = 0; i < numPieces_; ++i)
      if (!AssumeLive_(i))
        liveCalls += pStats_.solutions[i];

    std::cout << std::format(Locale, "\n{:L} Live() calls, {:.1f}% dead\n",
                             liveCalls, deadCount * 100. / liveCalls);

    if (showLiveStats)
    {
      std::cout <<
        "\nFor calls to IsLive that resulted in a dead assembly, the number of times\n"
        "that the given volume of the connected region was found dead\n";
      std::cout << "             0          10          20          30          40          50\n";
      for (int i = 0; i < 10; ++i)
      {
        std::cout << std::format("{} ", i);

        for (int j = 0; j < 60; j += 10)
          std::cout << std::format("{:12}", pStats_.deadHist[i + j]);
        std::cout << '\n';
      }

      // Split data
      std::cout <<
        "\nFor pieces not assumed live but found live, percent of IsLive calls resolved\n"
        "after finding N connected regions\n  ";
      for (int i = 1; i <= PuzzleStats::Splits; ++i)
        std::cout << std::format("{:8d}", i);
      std::cout << '\n';
      for (int i = 0; i < numPieces_; ++i)
        if (!AssumeLive_(i))
        {
          std::cout << std::format("{:2}: ", i);
          uint32_t s = 0;
          for (int j = 0; j < PuzzleStats::Splits; ++j)
            s += pStats_.splitData[i][j];
          for (int j = 0; j < PuzzleStats::Splits; ++j)
            if (pStats_.splitData[i][j])
              std::cout << std::format("{:8.2f}", pStats_.splitData[i][j] * 100. / s);
            else
              std::cout << "     .  ";
          std::cout << '\n';
        }
    }
  }
}

// *********************
// *                   *
// *   Woodbox Puzzle  *
// *                   *
// *********************

class Woodbox : public Puzzle
{
public:
  Woodbox(bool bobsShortcut = true);

  void setBob(bool bob) { bob_ = bob; }

protected:
  virtual bool LiveCheck(int volume, int pieceIndex) const override;
  virtual std::string Identify() const override;
  virtual bool ValidPose(const Piece&) const override;

private:
  static Piece canon[];
  bool bob_;
};

// *Piece 1 (the second piece) should not have any rotational symmetry (i.e.
// 24 distinct rotations). Otherwise multiple equivalent (rotated) solutions
// will be found, taking much more time.

Piece Woodbox::canon[] =
  {                     // Piece   Rotations    Translations    Poses
    0x000000000377ull,  //   0         12            16          192
    0x001000100333ull,  //   1          1*           12           12
    0x000000300333ull,  //   2         12            18          216
    0x000100010333ull,  //   3         24            12          288
    0x000200020333ull,  //   4         24            12          288
    0x000000110333ull,  //   5         24            18          432
    0x000000220333ull,  //   6         24            18          432
    0x000000030333ull   //   7         24            18          432
  };

Woodbox::Woodbox(bool bob)
  : Puzzle(canon, sizeof(canon) / sizeof(Piece)), bob_(bob)
{
}

std::string Woodbox::Identify() const
{
  return std::format("Woodbox {}Bob", bob_ ? "" : "no ");
}

// Since every piece has 8 cubes, a volume is live is it's divisible by 8
bool Woodbox::LiveCheck(int volume, int) const
{
  return (volume & 7) == 0;
}

// My friend Bob observed that since there are eight pieces and eight
// corners, every pose of every piece must include a corner.
bool Woodbox::ValidPose(const Piece& p) const
{
  return !(bob_ && p.Fits(0x9009000000009009ull));
}

// ********************
// *                  *
// *   Tetris Puzzle  *
// *                  *
// ********************

class Tetris : public Puzzle
{
public:
  Tetris();

protected:
  virtual bool LiveCheck(int volume, int pieceIndex) const override;
  virtual std::string Identify () const override;

private:
  static Piece canon[];
  static char liveCheckTable[2][64];
};

// 6-volume pieces first because doing the higher volume pieces in outer loops seems
// to reduce iteration count, and then 5-volume pieces sorted in order of increasing
// number of poses to minimize iteration count. 
Piece Tetris::canon[] = 
{                 // Piece   Rotations    Translations    Poses   Cubes
  0x00600232ull,  //   0         24            12          288      6
  0x01000117ull,  //   1          1*           12           12      6
  0x04000472ull,  //   2         24            12          288      6
  0x00100117ull,  //   3         24            12          288      6
  0x00000117ull,  //   4         12            16          192      5
  0x00260030ull,  //   5         12            18          216      5
  0x0000002Full,  //   6         24            12          288      5
  0x000000C7ull,  //   7         24            12          288      5
  0x00220007ull,  //   8         24            18          432      5
  0x00100017ull,  //   9         24            18          432      5
  0x01000132ull,  //   A         24            18          432      5
  0x00100033ull   //   B         24            27          648      5
};

Tetris::Tetris()
  : Puzzle(canon, sizeof(canon) / sizeof(Piece))
{
}

std::string Tetris::Identify() const
{
  return "Tetris";
}

char Tetris::liveCheckTable[2][64] =
{
  // After placing pieces 0 and 1, there are 2 6-cube pieces left.
  { 1, 0, 0, 0, 0, 1, 1, 0, 0, 0, 1, 1, 1, 0, 0, 1, 1, 1, 0, 0, 1, 1, 1, 0, 0, 1, 1, 1, 0, 0,
    1, 1, 1, 0, 0, 1, 1, 1, 0, 0, 1, 1, 1, 0, 0, 0, 1, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0
  },
  // After placing pieces 0, 1, and 2 there is 1 6-cube piece left.
  { 1, 0, 0, 0, 0, 1, 1, 0, 0, 0, 1, 1, 0, 0, 0, 1, 1, 0, 0, 0, 1, 1, 0, 0, 0, 1, 1, 0, 0, 0,
    1, 1, 0, 0, 0, 1, 1, 0, 0, 0, 1, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0
  }
};

bool Tetris::LiveCheck(int n, int piece) const
{
  return piece < 3 ? liveCheckTable[piece - 1][n] : n % 5 == 0;
}

// ********************
// *                  *
// *   Bedlam Puzzle  *
// *                  *
// ********************

class Bedlam : public Puzzle
{
public:
  Bedlam();

protected:
  virtual bool LiveCheck(int volume, int pieceIndex) const override;
  virtual std::string Identify () const override;

private:
  static Piece canon[];
};

// 5-volume pieces first, sorted in order of increasing poses, then the one 4-volume piece
Piece Bedlam::canon[] = 
{                 // Piece   Rotations    Translations    Poses
  0x00000272ull,  //   0          3            16           48
  0x00000632ull,  //   1          1*           16           16
  0x00000136ull,  //   2         12            16          192
  0x00020027ull,  //   3         12            18          216
  0x00040017ull,  //   4         12            18          216
  0x00060032ull,  //   5         12            18          216
  0x00040036ull,  //   6         24            18          432
  0x00020036ull,  //   7         24            18          432
  0x00220007ull,  //   8         24            18          432
  0x00010017ull,  //   9         24            18          432
  0x00700011ull,  //   A         24            18          432
  0x00020017ull,  //   B         24            18          432
  0x00100013ull   //   C         12            27          324
};

Bedlam::Bedlam()
  : Puzzle(canon, sizeof(canon) / sizeof(Piece))
{
}

std::string Bedlam::Identify() const
{
  return "Bedlam";
}

bool Bedlam::LiveCheck(int n, int) const
{
  int k = n % 5;
  return (k & 3) == 0;  // equivalent to k == 0 || k == 4
}

// ************************
// *                      *
// *  Bedlam Alternative  *
// *                      *
// ************************

// This version achieves slightly better dead percentage, as expected, but uses
// many more iterations and is substantialy slower.
class Bedlam2 : public Puzzle
{
public:
  Bedlam2();

protected:
  virtual bool LiveCheck(int volume, int pieceIndex) const override;
  virtual std::string Identify () const override;

private:
  static Piece canon[];
};

Piece Bedlam2::canon[] = 
{                 // Piece   Rotations    Translations    Poses
  0x00100013ull,  //   0         12            27          324
  0x00000632ull,  //   2          1*           16          384
  0x00000272ull,  //   1          3            16           48
  0x00000136ull,  //   3         12            16          192
  0x00020027ull,  //   4         12            18          216
  0x00040017ull,  //   5         12            18          216
  0x00060032ull,  //   6         12            18          216
  0x00040036ull,  //   7         24            18          432
  0x00020036ull,  //   8         24            18          432
  0x00220007ull,  //   9         24            18          432
  0x00010017ull,  //   A         24            18          432
  0x00700011ull,  //   B         24            18          432
  0x00020017ull   //   C         24            18          432
};

Bedlam2::Bedlam2()
  : Puzzle(canon, sizeof(canon) / sizeof(Piece))
{
}

std::string Bedlam2::Identify() const
{
  return "Bedlam2";
}

bool Bedlam2::LiveCheck(int n, int) const
{
  return n % 5 == 0;
}


// ************************************
// *                                  *
// *  Rick Eason's L-Elements Puzzle  *
// *                                  *
// ************************************

class L_Elements : public Puzzle
{
public:
  L_Elements(bool bobsShortcut = true);

  void setBob(bool bob) { bob_ = bob; }

protected:
  virtual bool LiveCheck(int volume, int pieceIndex) const override;
  virtual std::string Identify() const override;
  virtual bool ValidPose(const Piece&) const override;

private:
  static Piece canon[];
  bool bob_;
};

Piece L_Elements::canon[] =
{                 // Piece   Rotations    Translations    Poses    Size
  0x00000117ull,  //   0         12            16          192       5
  0x00000337ull,  //   1         24            16          384       7
  0x01170117ull,  //   2         12            12          144      10
  0x00130013ull,  //   3         12            27          324       6
  0x03770377ull,  //   4         12            12          144      16
  0x00000377ull,  //   5         12            16          192       8
  0x00170017ull,  //   6         24            18          432       8
  0x00000017ull,  //   7         24            24          576       4
};

L_Elements::L_Elements(bool bob)
  : Puzzle(canon, sizeof(canon) / sizeof(Piece)), bob_(bob)
{
}

std::string L_Elements::Identify() const
{
  return std::format("L_Elements {}Bob", bob_ ? "" : "no ");
}

bool L_Elements::LiveCheck(int volume, int pieceIndex) const
{
  return pieceIndex <= 2 ? (volume & 1) == 0 && volume >= 4 : (volume & 3) == 0;
}

// My friend Bob observed that since there are eight pieces and eight
// corners, every pose of every piece must include a corner.
bool L_Elements::ValidPose(const Piece& p) const
{
  return !(bob_ && p.Fits(0x9009000000009009ull));
}

// **********************
// *                    *
// *  Commandline Help  *
// *                    *
// **********************

constexpr const char* commandHelp()
{
  return
    "Commandline options executed in order. For option parameters <e>,\n"
    "1 enables the option and 0 disables.\n\n"
    "  bob=<e>      Use Bob's shortcut to solve Woodbox and L-Elements. Default {}\n"
    "  live=<e>     Use live pruning to solve puzzles. Default {}\n"
    "  pc=<n>       Print the first n solutions found. Default {}\n"
    "  rot=<n>      Solutions are printed at rotation 0 <= n < 24. Default {}\n"
    "  showlive=<e> If live=1, print live statistics. Default {}\n"
    "  threads=<n>  Solve using n threads. 0 for all available processors. Default {}\n"
    "  box          Solve the Woodbox 8-piece puzzle.\n"
    "  tetris       Solve the Tetris 12-piece puzzle.\n"
    "  bedlam       Solve the Bedlam 13-piece puzzle.\n"
    "  lel          Solve Rick Eason's 8-piece L-Elements puzzle\n"
    ;
}

// ******************
// *                *
// *  Main Program  *
// *                *
// ******************

int main(int argc, char* argv[])
{
  Piece::Init();

  bool live = true, bob = true, showLiveStats = false;
  int printCount = 4;
  unsigned int n, rot = 0;

  int processors = std::thread::hardware_concurrency();
  int numThreads = processors;

  if (argc < 2)
  {
    std::cout << std::format(commandHelp(), (int)bob, (int)live, printCount, rot,
                             (int)showLiveStats, numThreads);
    return 0;
  }

  std::cout << std::format("{} physical processors, inheritance version\n", processors);

  Woodbox    wbx;
  Tetris     tts;
  Bedlam     bed;
  Bedlam2    bed2;
  L_Elements lel;

  for (int arg = 1; arg < argc; ++arg)
  {
    std::string cmd = argv[arg];
    Puzzle* pz = nullptr;

    if (cmd == "box")
    {
      wbx.setBob(bob);
      pz = &wbx;
    }

    else if (cmd == "tetris")
      pz = &tts;

    else if (cmd == "bedlam")
      pz = &bed;

    else if (cmd == "bedlam2")
      pz = &bed2;

    else if (cmd == "lel")
    {
      lel.setBob(bob);
      pz = &lel;
    }

    else if (sscanf(argv[arg], "bob=%u", &n) == 1 && n <= 1)
      bob = n != 0;

    else if (sscanf(argv[arg], "live=%u", &n) == 1 && n <= 1)
      live = n != 0;

    else if (sscanf(argv[arg], "pc=%u", &n) == 1)
      printCount = n;

    else if (sscanf(argv[arg], "rot=%u", &n) == 1 && n < 24)
      rot = n;

    else if (sscanf(argv[arg], "showlive=%u", &n) == 1 && n <= 1)
      showLiveStats = n != 0;

    else if (sscanf(argv[arg], "threads=%u", &n) == 1 && n <= 16)
      numThreads = n > 0 ? n : processors;

    else
    {
      std::cout << std::format("\nCould not parse {}\n", argv[arg]);
      return 1;
    }

    if (pz)
      pz->Solve(rot, live, printCount, showLiveStats, numThreads);
  }

  return 0;
}
