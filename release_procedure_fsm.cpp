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

    ReleaseProcedureFsm::ReleaseProcedureFsm(IServiceLinks& links) : _links{links} {
        _links.Namf_Communication_N1N2messageTransfer(
                releaseCommand,
                n11::n2_ngap_payload{.command = n11::ngap_command::RESOURCE_RELEASE});
    }

    bool ReleaseProcedureFsm::waitingForNas() const {
        return _state == state::waiting_both || _state == state::waiting_nas;
    }

    bool ReleaseProcedureFsm::waitingForUpdates() const {
        return waitingForNas() || _state == state::waiting_ngap;
    }

    void ReleaseProcedureFsm::stopWaitingTimers() {
        if (waitingForNas()) {
            _links.StopTimer3592();
        }
        if (waitingForUpdates()) {
            _links.StopTimer();
        }
    }

    void ReleaseProcedureFsm::sendReleased(state next) {
        stopWaitingTimers();
        _state = next;
        _links.Nsmf_PDUSession_SMContextStatusNotify(
                n11::sm_context_status::RELEASED);
    }

    // amf response

    void ReleaseProcedureFsm::Namf_Communication_N1N2messageTransfer_Response(
            std::expected<n11::n1n2_transfer_cause, http2::status> cause) {

        if (_state != state::waiting_transfer_response && !waitingForUpdates()) {
            return;
        }
        if (!cause) {
            stopWaitingTimers();
            _state = state::done;
            return;
        }
        if (*cause != n11::n1n2_transfer_cause::N1_N2_TRANSFER_INITIATED) {
            sendReleased(state::done);
            return;
        }
        if (_state == state::waiting_transfer_response) {
            _state = state::waiting_both;
            _links.StartTimer();
            _links.StartTimer3592();
        }
    }

    // nas upd

    std::expected<void, n11::update_sm_context_error_cause>
    ReleaseProcedureFsm::Nsmf_PDUSession_UpdateSMContext(n11::nas_response) {
        if (_state == state::waiting_both) {
            _state = state::waiting_ngap;
            _links.StopTimer3592();
            return {};
        } else if (_state == state::waiting_nas) {
            sendReleased(state::notification_sent);
            return {};
        } else {
            return unexpectedUpdate;
        }
    }

    // ngap upd

    std::expected<void, n11::update_sm_context_error_cause>
    ReleaseProcedureFsm::Nsmf_PDUSession_UpdateSMContext(n11::ngap_response) {

        if (_state == state::waiting_both) {
            _state = state::waiting_nas;
            return {};
        } else if (_state == state::waiting_ngap) {
            sendReleased(state::notification_sent);
            return {};
        } else {
            return unexpectedUpdate;
        }
    }

    void ReleaseProcedureFsm::Nsmf_PDUSession_SMContextStatusNotify_Response() {
        if (_state == state::notification_sent) {
            _state = state::done;
        }
    }

    void ReleaseProcedureFsm::TimerExpired() {
        if (waitingForUpdates()) {
            sendReleased(state::done);
        }
    }

    void ReleaseProcedureFsm::Timer3592Expired(bool last) {
        if (!waitingForNas()) {
            return;
        }
        if (last) {
            sendReleased(state::done);
            return;
        }

        _links.Namf_Communication_N1N2messageTransfer(releaseCommand, std::nullopt);
    }
} // namespace smf