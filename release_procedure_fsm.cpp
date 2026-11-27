#include "release_procedure_fsm.hpp"

namespace smf {
    namespace {

        constexpr n11::n1_nas_payload releaseCommand{
                .command = n11::nas_command::PDU_SESSION_RELEASE,
                .cause = n11::nas_cause::REGULAR_DEACTIVATION};

        constexpr auto unexpectedUpdate =
                std::unexpected{
                        n11::update_sm_context_error_cause::UNSPECIFIED_NF_FAILURE};

    } // namespace

    ReleaseProcedureFsm::ReleaseProcedureFsm(IServiceLinks &links)
            : m_links{links} {
        m_links.Namf_Communication_N1N2messageTransfer(
                releaseCommand,
                n11::n2_ngap_payload{.command = n11::ngap_command::RESOURCE_RELEASE});
    }

    bool ReleaseProcedureFsm::waitingForNas() const {
        return m_state == state::waiting_both || m_state == state::waiting_nas;
    }

    bool ReleaseProcedureFsm::waitingForUpdates() const {
        return waitingForNas() || m_state == state::waiting_ngap;
    }

    void ReleaseProcedureFsm::stopWaitingTimers() {
        if (waitingForNas()) {
            m_links.StopTimer3592();
        }
        if (waitingForUpdates()) {
            m_links.StopTimer();
        }
    }

    void ReleaseProcedureFsm::sendReleased(state next) {
        stopWaitingTimers();
        m_state = next;
        m_links.Nsmf_PDUSession_SMContextStatusNotify(
                n11::sm_context_status::RELEASED);
    }

    // amf response

    void ReleaseProcedureFsm::Namf_Communication_N1N2messageTransfer_Response(
            std::expected<n11::n1n2_transfer_cause, http2::status> cause) {

        if (m_state != state::waiting_transfer_response && !waitingForUpdates()) {
            return;
        }

        if (!cause) {
            stopWaitingTimers();
            m_state = state::done;
            return;
        }

        if (*cause != n11::n1n2_transfer_cause::N1_N2_TRANSFER_INITIATED) {
            sendReleased(state::done);
            return;
        }

        if (m_state == state::waiting_transfer_response) {
            m_state = state::waiting_both;
            m_links.StartTimer();
            m_links.StartTimer3592();
        }
    }

    // nas

    std::expected<void, n11::update_sm_context_error_cause>
    ReleaseProcedureFsm::Nsmf_PDUSession_UpdateSMContext(n11::nas_response) {

        switch (m_state) {
            case state::waiting_both:
                m_state = state::waiting_ngap;
                m_links.StopTimer3592();
                return {};
            case state::waiting_nas:
                sendReleased(state::notification_sent);
                return {};
            default:
                return unexpectedUpdate;
        }
    }

    // ngap

    std::expected<void, n11::update_sm_context_error_cause>
    ReleaseProcedureFsm::Nsmf_PDUSession_UpdateSMContext(n11::ngap_response) { // перегрузка

        switch (m_state) {
            case state::waiting_both:
                m_state = state::waiting_nas;
                return {};
            case state::waiting_ngap:
                sendReleased(state::notification_sent);
                return {};
            default:
                return unexpectedUpdate;
        }
    }

    void ReleaseProcedureFsm::Nsmf_PDUSession_SMContextStatusNotify_Response() {
        if (m_state == state::notification_sent) {
            m_state = state::done;
        }
    }

    void ReleaseProcedureFsm::TimerExpired() {
        if (waitingForUpdates()) {
            sendReleased(state::done);
        }
    }

    // t3592

    void ReleaseProcedureFsm::Timer3592Expired(bool last) {
        if (!waitingForNas()) {
            return;
        }
        if (last) {
            sendReleased(state::done);
            return;
        }

        m_links.Namf_Communication_N1N2messageTransfer(releaseCommand, std::nullopt);
    }
} // namespace smf