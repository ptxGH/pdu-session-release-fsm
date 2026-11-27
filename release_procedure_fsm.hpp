#pragma once

#include <expected>

#include "http2.hpp"
#include "n11.hpp"
#include "service_links.hpp"

namespace smf {

class ReleaseProcedureFsm {
public:
    ReleaseProcedureFsm(IServiceLinks &links);

    // Входящие запросы
    std::expected<void, n11::update_sm_context_error_cause>
        Nsmf_PDUSession_UpdateSMContext(n11::ngap_response);

    std::expected<void, n11::update_sm_context_error_cause>
        Nsmf_PDUSession_UpdateSMContext(n11::nas_response);

    // Ответы на запросы, сделанные через IServiceLinks
    void Namf_Communication_N1N2messageTransfer_Response(
        std::expected<n11::n1n2_transfer_cause, http2::status> cause);

    void Nsmf_PDUSession_SMContextStatusNotify_Response();

    // Таймеры
    void TimerExpired();
    void Timer3592Expired(bool last);

    // Проверка завершения работы
    bool isDone() const { return m_state == state::done; }

private:
    enum class state {
        waiting_transfer_response,
        waiting_both,
        waiting_nas,
        waiting_ngap,
        notification_sent,
        done
    } m_state{state::waiting_transfer_response};

    bool waitingForNas() const;
    bool waitingForUpdates() const;
    void stopWaitingTimers();
    void sendReleased(state next);

    IServiceLinks &m_links;
};

} // namespace smf