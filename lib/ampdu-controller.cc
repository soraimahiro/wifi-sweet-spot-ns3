#include "ampdu-controller.h"

#include <algorithm>
#include <cctype>
#include <utility>

namespace sweetspot
{

FixedController::FixedController(std::string name, uint32_t size)
    : m_name(std::move(name)),
      m_size(size)
{
}

std::string
FixedController::GetName() const
{
    return m_name;
}

uint32_t
FixedController::GetInitialSize() const
{
    return m_size;
}

bool
FixedController::IsDynamic() const
{
    return false;
}

uint32_t
FixedController::Update(uint32_t /* current */, const ControllerInput& /* input */)
{
    return m_size;
}

LinearController::LinearController(const ControllerParams& params, std::string name)
    : m_name(std::move(name)),
      m_params(params)
{
}

std::string
LinearController::GetName() const
{
    return m_name;
}

uint32_t
LinearController::GetInitialSize() const
{
    return m_params.maxAmpdu;
}

uint32_t
LinearController::Update(uint32_t current, const ControllerInput& input)
{
    if (input.maxVoipDelay > m_params.latencyBudget)
    {
        const uint32_t decrease = m_params.aggressiveness * m_params.step;
        if (current < decrease)
        {
            return m_params.minAmpdu;
        }
        return std::max(current - decrease, m_params.minAmpdu);
    }
    return std::min(current + m_params.step, m_params.maxAmpdu);
}

GeometricController::GeometricController(const ControllerParams& params)
    : m_params(params)
{
}

std::string
GeometricController::GetName() const
{
    return "m2";
}

uint32_t
GeometricController::GetInitialSize() const
{
    return m_params.maxAmpdu;
}

uint32_t
GeometricController::Update(uint32_t current, const ControllerInput& input)
{
    // Strictly below the budget increases (v199 tests '<' here, unlike m1)
    if (input.maxVoipDelay < m_params.latencyBudget)
    {
        return std::min(static_cast<uint32_t>(current * m_params.m2Increase), m_params.maxAmpdu);
    }
    return std::max(static_cast<uint32_t>(current * m_params.m2Decrease), m_params.minAmpdu);
}

FourDelayController::FourDelayController(const ControllerParams& params)
    : m_params(params)
{
}

std::string
FourDelayController::GetName() const
{
    return "four-delay";
}

uint32_t
FourDelayController::GetInitialSize() const
{
    return m_params.maxAmpdu;
}

uint32_t
FourDelayController::Update(uint32_t current, const ControllerInput& input)
{
    if (input.voipDelays.empty())
    {
        m_count = 0;
        return current;
    }

    const double delay = input.maxVoipDelay;
    if (m_count < m_values.size())
    {
        m_values[m_count++] = delay;
    }
    else
    {
        for (std::size_t i = 0; i + 1 < m_values.size(); ++i)
        {
            m_values[i] = m_values[i + 1];
        }
        m_values.back() = delay;
    }

    double score = delay;
    if (m_count == m_values.size())
    {
        // Least-squares slope for sample positions 0, 1, 2, 3
        const double slope =
            (-3.0 * m_values[0] - m_values[1] + m_values[2] + 3.0 * m_values[3]) / 10.0;
        score = m_values[3] + std::max(0.0, slope);
    }

    int64_t change = 0;
    if (delay > m_params.latencyBudget)
    {
        change = -static_cast<int64_t>(m_params.step);
    }
    else if (delay == m_params.latencyBudget)
    {
        change = 0;
    }
    else if (m_count < m_values.size())
    {
        change = 0; // warmup: wait for 4 consecutive samples
    }
    else if (score >= m_params.latencyBudget)
    {
        change = 0; // trend_hold: rising delay predicted to hit budget
    }
    else
    {
        change = static_cast<int64_t>(m_params.step);
    }

    return static_cast<uint32_t>(std::clamp<int64_t>(static_cast<int64_t>(current) + change,
                                                     m_params.minAmpdu,
                                                     m_params.maxAmpdu));
}

void
FourDelayController::Reset()
{
    m_count = 0;
}

std::vector<std::string>
GetControllerNames()
{
    return {"noagg", "always", "m1", "m1-orig", "m2", "four-delay"};
}

std::unique_ptr<AmpduController>
CreateController(const std::string& name, const ControllerParams& params)
{
    if (name == "noagg")
    {
        return std::make_unique<FixedController>(name, 0);
    }
    if (name == "always")
    {
        return std::make_unique<FixedController>(name, params.maxAmpdu);
    }
    if (name == "m1")
    {
        ControllerParams p = params;
        p.aggressiveness = 1;
        return std::make_unique<LinearController>(p, "m1");
    }
    if (name == "m1-orig")
    {
        ControllerParams p = params;
        p.aggressiveness = 10;
        return std::make_unique<LinearController>(p, "m1-orig");
    }
    if (name == "m2")
    {
        return std::make_unique<GeometricController>(params);
    }
    if (name == "four-delay")
    {
        return std::make_unique<FourDelayController>(params);
    }
    if (name.rfind("fixed-", 0) == 0 && name.size() > 6)
    {
        std::string numStr = name.substr(6);
        uint32_t multiplier = 1;
        if (!numStr.empty() && (numStr.back() == 'k' || numStr.back() == 'K'))
        {
            multiplier = 1000;
            numStr.pop_back();
        }
        if (!numStr.empty() &&
            std::all_of(numStr.begin(), numStr.end(), [](unsigned char c) { return std::isdigit(c); }))
        {
            const uint64_t bytes = std::stoull(numStr) * multiplier;
            const uint32_t clamped =
                static_cast<uint32_t>(std::min<uint64_t>(bytes, params.maxAmpdu));
            return std::make_unique<FixedController>(name, clamped);
        }
    }
    return nullptr;
}

} // namespace sweetspot
