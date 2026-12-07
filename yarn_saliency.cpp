#include <yarn_vm.h>
#include <yarn_spinner.pb.h>
#include <algorithm>
#include <random>
#include <ranges>

using namespace Yarn;

void YarnVM::setSaliencyFirst()
{
    this->saliencyStrategy = nullptr;
}

void YarnVM::setSaliencyRandom()
{
    auto& generator = this->generator;
    this->saliencyStrategy = [&generator](std::vector<YarnVM::SaliencyOption>& opts) -> const YarnVM::SaliencyOption&
    {
        std::uniform_int_distribution<> rnd(0, opts.size()-1);
        return opts[rnd(generator)];
    };
}

void YarnVM::setSaliencyBest()
{
    this->saliencyStrategy = [](std::vector<YarnVM::SaliencyOption>& opts) -> const YarnVM::SaliencyOption&
    {
        std::ranges::sort(opts, {}, &SaliencyOption::saliency);
        return opts.back();
    };
}

void YarnVM::setSaliencyBestLeastRecent()
{
    this->saliencyStrategy = [this](std::vector<YarnVM::SaliencyOption>& opts) -> const YarnVM::SaliencyOption&
    {
        std::ranges::sort
        (opts,
            [this](const YarnVM::SaliencyOption& a, const YarnVM::SaliencyOption& b)
            {
                if (saliencyOptionSelected[a.contentID] != saliencyOptionSelected[a.contentID])
                {
                    return saliencyOptionSelected[a.contentID] < saliencyOptionSelected[a.contentID];
                }
                else
                {
                    return a.saliency > b.saliency;
                }
            }
        );

        return opts.front();
    };
}

/*
"We've had some conversations internally about how we want this to work.
BestLeastRecently*
If you group by view count and then by score, you end up seeing every item, with the highest score items first.
If you group by score and then by view count, you end up seeing only the items that have the highest score."

https://github.com/YarnSpinnerTool/IssuesDiscussion/issues/95
https://github.com/YarnSpinnerTool/YarnSpinner/blob/main/YarnSpinner/Saliency/RandomBestLeastRecentlyViewedSaliencyStrategy.cs
*/
void YarnVM::setSaliencyRandomBestLeastRecent()
{
    this->saliencyStrategy = [this](std::vector<YarnVM::SaliencyOption>& opts) -> const YarnVM::SaliencyOption&
    {
        const auto& comparator = [this](const YarnVM::SaliencyOption& a, const YarnVM::SaliencyOption& b)
        {
            if (saliencyOptionSelected[a.contentID] != saliencyOptionSelected[a.contentID])
            {
                return saliencyOptionSelected[a.contentID] < saliencyOptionSelected[a.contentID];
            }
            else
            {
                return a.saliency > b.saliency;
            }
        };

        std::ranges::sort(opts, comparator);

        auto endIt = std::ranges::upper_bound(opts, opts[0], comparator);

        std::span returnCandidates(opts.begin(), endIt);

        std::uniform_int_distribution<> rnd(0, returnCandidates.size()-1);

        return returnCandidates[rnd(this->generator)];
    };
}
