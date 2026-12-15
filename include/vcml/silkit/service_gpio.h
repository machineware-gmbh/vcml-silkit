/******************************************************************************
 *                                                                            *
 * Copyright (C) 2026 MachineWare GmbH                                        *
 * All Rights Reserved                                                        *
 *                                                                            *
 * This work is licensed under the terms described in the LICENSE file found  *
 * in the root directory of this source tree.                                 *
 *                                                                            *
 ******************************************************************************/

#ifndef VCML_SILKIT_SERVICE_GPIO_H
#define VCML_SILKIT_SERVICE_GPIO_H

#include "vcml/core/types.h"
#include "vcml/core/systemc.h"
#include "vcml/core/module.h"
#include "vcml/core/model.h"

#include "vcml/properties/property.h"
#include "vcml/protocols/gpio.h"

#include "participant.h"
#include "service.h"
#include "silkit.h"

namespace vcml {
namespace silkit {

class service_gpio : public service, public gpio_host
{
private:
    struct gpio_event {
        size_t idx;
        gpio_vector vector;
        bool state;
    };

    unordered_map<size_t, SilKit::Services::PubSub::IDataPublisher*> m_pubs;
    unordered_map<size_t, SilKit::Services::PubSub::IDataSubscriber*> m_subs;

    mutable mutex m_mtx;
    queue<gpio_event> m_rx;
    sc_event m_ev;

    virtual void gpio_transport(const gpio_target_socket& socket,
                                gpio_payload& tx) override;
    void gpio_transmit();

public:
    property<string> controller_name;
    property<string> topic;
    gpio_target_array<> gpio_in;
    gpio_initiator_array<> gpio_out;

    string topic_name(size_t idx) const;

    virtual void start_of_simulation() override;

    service_gpio(const sc_module_name& nm, participant& part);
    virtual ~service_gpio();
    VCML_KIND(silkit::service_gpio);

    virtual const char* version() const override;

    void send_to_host(size_t idx, const gpio_payload& tx);
    void send_to_guest(size_t idx, const gpio_payload& tx);
};

} // namespace silkit
} // namespace vcml

#endif
