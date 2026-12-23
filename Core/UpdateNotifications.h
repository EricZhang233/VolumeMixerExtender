#pragma once

#include "UpdateService.h"

namespace vmex::update
{
    struct ActionQueue final
    {
        std::mutex mutex;
        std::condition_variable_any wake;
        std::wstring pending;
        std::wstring Wait(std::stop_token stop);
    };

    class Notifications final
    {
    public:
        Notifications();
        ~Notifications();
        Notifications(const Notifications&) = delete;
        Notifications& operator=(const Notifications&) = delete;
        std::shared_ptr<ActionQueue> actions = std::make_shared<ActionQueue>();
        void Offer(const Release& release);
        void Failed(const std::wstring& version, bool recording = false, std::wstring code = {});
        bool ConsumeFailure();
        void Remind(const std::wstring& version, bool ignore);
    private:
        unsigned long m_cookie = 0;
    };
}
