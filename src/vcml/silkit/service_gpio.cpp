/******************************************************************************
 *                                                                            *
 * Copyright (C) 2026 MachineWare GmbH                                        *
 * All Rights Reserved                                                        *
 *                                                                            *
 * This work is licensed under the terms described in the LICENSE file found  *
 * in the root directory of this source tree.                                 *
 *                                                                            *
 ******************************************************************************/

#include "vcml/silkit/service_gpio.h"
#include "vcml/silkit/version.h"

#include "silkit/SilKit.hpp"
#include "silkit/services/all.hpp"
#include "silkit/util/serdes/Serialization.hpp"

namespace vcml {
namespace silkit {

using namespace SilKit::Services::PubSub;
using namespace SilKit::Util::SerDes;

static vector<u8> to_silkit_gpio(const gpio_payload& tx) {
    Serializer serializer;
    serializer.Serialize(tx.state);
    if (tx.vector != GPIO_NO_VECTOR)
        serializer.Serialize((u64)tx.vector, 64);
    return serializer.ReleaseBuffer();
}

static gpio_payload to_vcml_gpio(const SilKit::Util::Span<const u8>& data) {
    Deserializer deserializer(SilKit::Util::ToStdVector(data));
    gpio_payload tx{};
    tx.state = deserializer.Deserialize<bool>();
    tx.vector = GPIO_NO_VECTOR;
    if (data.size() >= sizeof(u8) + sizeof(u64))
        tx.vector = (gpio_vector)deserializer.Deserialize<u64>(64);
    return tx;
}

void service_gpio::send_to_host(size_t idx, const gpio_payload& tx) {
    auto it = m_pubs.find(idx);
    if (it != m_pubs.end())
        it->second->Publish(to_silkit_gpio(tx));
}

void service_gpio::send_to_guest(size_t idx, const gpio_payload& tx) {
    lock_guard<mutex> guard(m_mtx);
    m_rx.push({ idx, tx.vector, tx.state });
    on_next_update([&]() -> void { m_ev.notify(SC_ZERO_TIME); });
}

void service_gpio::gpio_transport(const gpio_target_socket& socket,
                                  gpio_payload& tx) {
    if (part().mode == SILKIT_MODE_OFF)
        return;

    send_to_host(gpio_in.index_of(socket), tx);
}

void service_gpio::gpio_transmit() {
    if (part().mode == SILKIT_MODE_OFF)
        return;

    while (true) {
        wait(m_ev);

        while (true) {
            gpio_event event;

            {
                lock_guard<mutex> guard(m_mtx);
                if (m_rx.empty())
                    break;
                event = m_rx.front();
                m_rx.pop();
            }

            gpio_out[event.idx].write(event.state, event.vector);
        }
    }
}

service_gpio::service_gpio(const sc_module_name& nm, participant& part):
    service(nm, part, "service_gpio"),
    gpio_host(),
    m_pubs(),
    m_subs(),
    m_mtx(),
    m_rx(),
    m_ev("rxev"),
    controller_name("controller_name", "vcml_default_controller"),
    topic("topic", "vcml_default_gpio"),
    gpio_in("gpio_in"),
    gpio_out("gpio_out") {
    SC_HAS_PROCESS(service_gpio);
    SC_THREAD(gpio_transmit);
}

string service_gpio::topic_name(size_t idx) const {
    return mkstr("%s_%zu", topic.get().c_str(), idx);
}

void service_gpio::start_of_simulation() {
    if (part().mode == SILKIT_MODE_OFF)
        return;

    for (auto& [idx, socket] : gpio_in) {
        const string name = mkstr("%s_pub_%zu", controller_name.get().c_str(),
                                  idx);
        const PubSubSpec spec(topic_name(idx), MediaTypeData());
        auto* pub = part().silkit_part()->CreateDataPublisher(name, spec, 1);
        VCML_ERROR_ON(!pub, "no silkit data publisher created");
        m_pubs[idx] = pub;
    }

    for (auto& [idx, socket] : gpio_out) {
        const string name = mkstr("%s_sub_%zu", controller_name.get().c_str(),
                                  idx);
        const PubSubSpec spec(topic_name(idx), MediaTypeData());

        const size_t line = idx;
        DataMessageHandler handler = [this, line](IDataSubscriber*,
                                                  const DataMessageEvent& ev) {
            try {
                send_to_guest(line, to_vcml_gpio(ev.data));
            } catch (std::exception& ex) {
                log_error("invalid gpio message on %s: %s",
                          topic_name(line).c_str(), ex.what());
            }
        };

        auto* sub = part().silkit_part()->CreateDataSubscriber(name, spec,
                                                               handler);
        VCML_ERROR_ON(!sub, "no silkit data subscriber created");
        m_subs[idx] = sub;
    }
}

service_gpio::~service_gpio() {
}

const char* service_gpio::version() const {
    return VCML_SILKIT_VERSION_STRING;
}

VCML_EXPORT_MODEL(vcml::silkit::service_gpio, name, args) {
    return new service_gpio(name, participant::instance());
}

} // namespace silkit
} // namespace vcml
