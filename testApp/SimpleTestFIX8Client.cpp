#include <iostream>
#include <memory>
#include <fstream>
#include <cstdlib>
#include <sstream>
#include <unordered_map>
#include <thread>
#include <chrono>
#include <atomic>

#include <fix8/f8includes.hpp>
#include <fix8/usage.hpp>

#include "generated/FIX42_types.hpp"
#include "generated/FIX42_router.hpp"
#include "generated/FIX42_classes.hpp"

using namespace std;
using namespace FIX8;
using namespace FIX42;

class MaxxTraderRouter : public Router
{
public:
    virtual bool operator() (const unsigned seqnum, const Message*& msg) const
    {
        cout << "Message: " << msg->get_msgtype() << " (Seq: " << seqnum << ")" << endl;
        
        if (msg->get_msgtype() == "3") { 
            FIX42::Text text;
            FIX42::RefSeqNum ref_seq_num;
            if (msg->get(text)) {
                cout << "Reject reason: " << text() << endl;
            }
            if (msg->get(ref_seq_num)) {
                cout << "RefSeqNum: " << ref_seq_num() << endl;
            }
        }
        else if (msg->get_msgtype() == "8") { 
            FIX42::ExecType exec_type;    
            FIX42::OrdStatus ord_status;  
            FIX42::OrderID order_id;      
            FIX42::ClOrdID cl_ord_id;     
            FIX42::CumQty cum_qty;        
            FIX42::LeavesQty leaves_qty;  
            FIX42::AvgPx avg_px;          
            FIX42::LastPx last_px;        
            FIX42::LastShares last_shares;
            FIX42::Text er_text;          

            cout << "ExecutionReport: ";
            if (msg->get(order_id))    cout << "OrderID=" << order_id() << " ";
            if (msg->get(cl_ord_id))   cout << "ClOrdID=" << cl_ord_id() << " ";
            if (msg->get(exec_type))   cout << "ExecType=" << exec_type() << " ";
            if (msg->get(ord_status))  cout << "OrdStatus=" << ord_status() << " ";
            if (msg->get(cum_qty))     cout << "CumQty=" << cum_qty() << " ";
            if (msg->get(leaves_qty))  cout << "LeavesQty=" << leaves_qty() << " ";
            if (msg->get(avg_px))      cout << "AvgPx=" << avg_px() << " ";
            if (msg->get(last_px))     cout << "LastPx=" << last_px() << " ";
            if (msg->get(last_shares)) cout << "LastQty=" << last_shares() << " ";
            if (msg->get(er_text))     cout << "Text=" << er_text() << " ";
            cout << endl;
        }
        
        return true;
    }
};

class MaxxTraderClientSession : public Session
{
    MaxxTraderRouter _router;
    std::atomic<bool> _logged_in{false};
    std::unordered_map<std::string, std::string> _last_clordid_by_key;

    static std::string make_key(const std::string& symbol, char side)
    {
        std::string key;
        key.reserve(symbol.size() + 2);
        key.append(symbol);
        key.push_back('|');
        key.push_back(side);
        return key;
    }

    void set_last_clordid_for(const std::string& symbol, char side, const std::string& clordid)
    {
        _last_clordid_by_key[make_key(symbol, side)] = clordid;
    }

    bool get_last_clordid_for(const std::string& symbol, char side, std::string& out) const
    {
        const auto it = _last_clordid_by_key.find(make_key(symbol, side));
        if (it == _last_clordid_by_key.end()) return false;
        out = it->second;
        return true;
    }

public:
    MaxxTraderClientSession(const F8MetaCntx& ctx, const SessionID& sid,
                           Persister *persist=nullptr,
                           Logger *logger=nullptr, Logger *plogger=nullptr)
        : Session(ctx, sid, persist, logger, plogger), _router() {}


private:
std::string generate_numeric_order_id() {
    static int counter = 1;
    return std::to_string(counter++);
}


public:
    static const char* session_state_name(const States::SessionStates state)
    {
        switch (state)
        {
            case States::st_none: return "st_none";
            case States::st_continuous: return "st_continuous";
            case States::st_session_terminated: return "st_session_terminated";
            case States::st_wait_for_logon: return "st_wait_for_logon";
            case States::st_not_logged_in: return "st_not_logged_in";
            case States::st_logon_sent: return "st_logon_sent";
            case States::st_logon_received: return "st_logon_received";
            case States::st_logoff_sent: return "st_logoff_sent";
            case States::st_logoff_received: return "st_logoff_received";
            case States::st_test_request_sent: return "st_test_request_sent";
            case States::st_sequence_reset_sent: return "st_sequence_reset_sent";
            case States::st_sequence_reset_received: return "st_sequence_reset_received";
            case States::st_resend_request_sent: return "st_resend_request_sent";
            case States::st_resend_request_received: return "st_resend_request_received";
            case States::st_num_states: return "st_num_states";
        }
        return "unknown";
    }

    bool handle_application(const unsigned seqnum, const Message *&msg) override
    {
        cout << "Received message: " << msg->get_msgtype() << " (Seq: " << seqnum << ")" << endl;
        // Update last ClOrdID from ExecutionReport when possible
        if (msg->get_msgtype() == "8")
        {
            FIX42::ClOrdID cl_ord_id;
            FIX42::Symbol symbol;
            FIX42::Side side;
            if (msg->get(cl_ord_id) && msg->get(symbol) && msg->get(side))
            {
                set_last_clordid_for(symbol(), side(), cl_ord_id());
                cout << "Updated last ClOrdID for " << symbol() << "/" << (int)side() << ": " << cl_ord_id() << endl;
            }
        }
        return _router(seqnum, msg);
    }

    void send_market_order(const std::string& symbol, char side, double quantity)
    {
        auto *nos = new FIX42::NewOrderSingle();
        std::string currency = symbol;
        const std::size_t slash_pos = symbol.find('/');
        if (slash_pos != std::string::npos && slash_pos > 0)
            currency = symbol.substr(0, slash_pos);
        if (currency.size() > 3) currency = currency.substr(0, 3);

        const std::string cl_ord_id_value = generate_numeric_order_id();

        *nos << new FIX42::TransactTime
             << new FIX42::ClOrdID(cl_ord_id_value)
             << new FIX42::HandlInst(FIX42::HandlInst_AUTOMATED_EXECUTION_ORDER_PRIVATE_NO_BROKER_INTERVENTION)
             << new FIX42::Symbol(symbol)
             << new FIX42::Side(side)
             << new FIX42::OrderQty(quantity)
             << new FIX42::OrdType(FIX42::OrdType_MARKET)
             << new FIX42::TimeInForce(FIX42::TimeInForce_DAY)
             << new FIX42::Currency(currency)
             << new FIX42::SecurityType("FX SPOT");

        const char* env_password = std::getenv("FIX_PASSWORD");
        const char* password_value = env_password && *env_password ? env_password : "S5juxEYvrJ";
        nos->add_field(554, 0, new Field<f8String, 554>(password_value), false);

        send(nos);
        cout << "Sent NewOrderSingle MARKET: Symbol=" << symbol
             << " Side=" << side << " Qty=" << quantity
             << " ClOrdID=" << cl_ord_id_value << endl;
        set_last_clordid_for(symbol, side, cl_ord_id_value);
    }

    void send_cancel_order(const std::string& origClOrdID, const std::string& symbol, char side)
    {
        auto *ocr = new FIX42::OrderCancelRequest();
        const std::string cl_ord_id_value = generate_numeric_order_id();
        *ocr << new FIX42::TransactTime
             << new FIX42::OrigClOrdID(origClOrdID)
             << new FIX42::ClOrdID(cl_ord_id_value)
             << new FIX42::Symbol(symbol)
             << new FIX42::Side(side);

        const char* env_password = std::getenv("FIX_PASSWORD");
        const char* password_value = env_password && *env_password ? env_password : "S5juxEYvrJ";
        ocr->add_field(554, 0, new Field<f8String, 554>(password_value), false);

        send(ocr);
        cout << "Sent OrderCancelRequest: OrigClOrdID=" << origClOrdID
             << " NewClOrdID=" << cl_ord_id_value
             << " Symbol=" << symbol << " Side=" << side << endl;
    }

    void send_replace_order(const std::string& origClOrdID, const std::string& symbol, char side,
                            double newQuantity)
    {
        auto *crr = new FIX42::OrderCancelReplaceRequest();
        const std::string cl_ord_id_value = generate_numeric_order_id();
        *crr << new FIX42::TransactTime
             << new FIX42::OrigClOrdID(origClOrdID)
             << new FIX42::ClOrdID(cl_ord_id_value)
             << new FIX42::HandlInst(FIX42::HandlInst_AUTOMATED_EXECUTION_ORDER_PRIVATE_NO_BROKER_INTERVENTION)
             << new FIX42::Symbol(symbol)
             << new FIX42::Side(side)
             << new FIX42::OrderQty(newQuantity)
             << new FIX42::OrdType(FIX42::OrdType_MARKET)
             << new FIX42::TimeInForce(FIX42::TimeInForce_DAY);

        const char* env_password = std::getenv("FIX_PASSWORD");
        const char* password_value = env_password && *env_password ? env_password : "S5juxEYvrJ";
        crr->add_field(554, 0, new Field<f8String, 554>(password_value), false);

        send(crr);
        cout << "Sent OrderCancelReplaceRequest: OrigClOrdID=" << origClOrdID
             << " NewClOrdID=" << cl_ord_id_value
             << " Symbol=" << symbol << " Side=" << side << " NewQty=" << newQuantity << endl;
        set_last_clordid_for(symbol, side, cl_ord_id_value);
    }

public:
    bool cancel_last_for(const std::string& symbol, char side)
    {
        std::string last_id;
        if (!get_last_clordid_for(symbol, side, last_id))
        {
            cout << "No last ClOrdID stored for " << symbol << " side=" << side << endl;
            return false;
        }
        send_cancel_order(last_id, symbol, side);
        return true;
    }

    bool replace_last_for(const std::string& symbol, char side, double newQty)
    {
        std::string last_id;
        if (!get_last_clordid_for(symbol, side, last_id))
        {
            cout << "No last ClOrdID stored for " << symbol << " side=" << side << endl;
            return false;
        }
        send_replace_order(last_id, symbol, side, newQty);
        return true;
    }

    bool handle_logon(const unsigned seqnum, const Message *msg) override
    {
        (void)msg; 
        cout << " Logon received (Seq: " << seqnum << ")" << endl;
        _logged_in.store(true);
        try {
            send_market_order("USD/INR", FIX42::Side_BUY, 100000);
        } catch (const std::exception& e) {
            cout << "Failed to send NewOrderSingle: " << e.what() << endl;
        }
        return true;
    }

    void state_change(const States::SessionStates before, const States::SessionStates after) override
    {
        cout << "Session state changed: " << static_cast<int>(before)
             << " (" << session_state_name(before) << ") -> "
             << static_cast<int>(after) << " (" << session_state_name(after) << ")" << endl;

        if (after == States::st_logon_sent)
        {
            cout << "Sending Logon..." << endl;
        }
        else if (after == States::st_logon_received)
        {
            cout << "Logged in." << endl;
            _logged_in.store(true);
        }
        else if (after == States::st_session_terminated)
        {
            cout << "Session terminated." << endl;
        }
    }

public:
    bool is_logged_in() const { return _logged_in.load(); }
};

int main()
{
    cout << "Starting FIX8 client - Letting FIX8 handle sequence numbers automatically" << endl;

    try
    {
        string config_file = "/home/dixit/testApplication/maxxtrader.xml";
        cout << "Config: " << config_file << endl;

        ifstream config_check(config_file);
        if (!config_check.good()) {
            cout << "Configuration file not found: " << config_file << endl;
            return 1;
        }
        config_check.close();

        system("mkdir -p ./run ./logs");

        const string session_name = "FIXConfig";
        unique_ptr<ClientSessionBase> client(
            new ClientSession<MaxxTraderClientSession>(FIX42_ctx(), config_file, session_name)
        );

        if (!client) {
            cout << "Failed to create client session" << endl;
            return 1;
        }

        client->start(false, 0, 0, client->session_ptr()->get_login_parameters()._davi());
        auto* session = static_cast<ClientSession<MaxxTraderClientSession>*>(client.get())->session_ptr();

        const int max_wait_seconds = 10;
        int waited_seconds = 0;
        while (!session->is_logged_in() && waited_seconds < max_wait_seconds)
        {
            std::this_thread::sleep_for(std::chrono::seconds(1));
            ++waited_seconds;
        }
        if (!session->is_logged_in())
        {
            cout << "Logon not established within " << max_wait_seconds << " seconds. Quitting." << endl;
            return 1;
        }

        cout << "Session started. Commands: market <SYM> <BUY|SELL> <QTY> | cancel <OrigClOrdID> <SYM> <BUY|SELL> | replace <OrigClOrdID> <SYM> <BUY|SELL> <NEW_QTY> | cancel_last <SYM> <BUY|SELL> | replace_last <SYM> <BUY|SELL> <NEW_QTY> | quit" << endl;

        std::string line;
        while (true) {
            cout << "> ";
            if (!std::getline(std::cin, line)) break;
            if (line.empty()) continue;

            std::istringstream iss(line);
            std::string cmd; iss >> cmd;
            if (cmd == "quit" || cmd == "exit") break;
            if (cmd == "market") {
                std::string sym, sideStr; double qty{};
                iss >> sym >> sideStr >> qty;
                if (sym.empty() || (sideStr != "BUY" && sideStr != "SELL") || qty <= 0) {
                    cout << "Usage: market <SYM> <BUY|SELL> <QTY>" << endl;
                    continue;
                }
                char side = (sideStr == "BUY") ? FIX42::Side_BUY : FIX42::Side_SELL;
                session->send_market_order(sym, side, qty);
            } else if (cmd == "cancel") {
                std::string origId, sym, sideStr; iss >> origId >> sym >> sideStr;
                if (origId.empty() || sym.empty() || (sideStr != "BUY" && sideStr != "SELL")) {
                    cout << "Usage: cancel <OrigClOrdID> <SYM> <BUY|SELL>" << endl;
                    continue;
                }
                char side = (sideStr == "BUY") ? FIX42::Side_BUY : FIX42::Side_SELL;
                session->send_cancel_order(origId, sym, side);
            } else if (cmd == "replace") {
                std::string origId, sym, sideStr; double newQty{};
                iss >> origId >> sym >> sideStr >> newQty;
                if (origId.empty() || sym.empty() || (sideStr != "BUY" && sideStr != "SELL") || newQty <= 0) {
                    cout << "Usage: replace <OrigClOrdID> <SYM> <BUY|SELL> <NEW_QTY>" << endl;
                    continue;
                }
                char side = (sideStr == "BUY") ? FIX42::Side_BUY : FIX42::Side_SELL;
                session->send_replace_order(origId, sym, side, newQty);
            } else if (cmd == "cancel_last") {
                std::string sym, sideStr; iss >> sym >> sideStr;
                if (sym.empty() || (sideStr != "BUY" && sideStr != "SELL")) {
                    cout << "Usage: cancel_last <SYM> <BUY|SELL>" << endl;
                    continue;
                }
                char side = (sideStr == "BUY") ? FIX42::Side_BUY : FIX42::Side_SELL;
                session->cancel_last_for(sym, side);
            } else if (cmd == "replace_last") {
                std::string sym, sideStr; double newQty{}; iss >> sym >> sideStr >> newQty;
                if (sym.empty() || (sideStr != "BUY" && sideStr != "SELL") || newQty <= 0) {
                    cout << "Usage: replace_last <SYM> <BUY|SELL> <NEW_QTY>" << endl;
                    continue;
                }
                char side = (sideStr == "BUY") ? FIX42::Side_BUY : FIX42::Side_SELL;
                session->replace_last_for(sym, side, newQty);
            } else {
                cout << "Unknown command" << endl;
            }
        }

        return 0;
    }
    catch (const f8Exception& e)
    {
        cout << "FIX8 Exception: " << e.what() << endl;
        return 1;
    }
    catch (const std::exception& e)
    {
        cout << "Standard Exception: " << e.what() << endl;
        return 1;
    }
    catch (...)
    {
        cout << "Unknown Exception" << endl;
        return 1;
    }
}