// license:GPLv3+

#include "Plugin.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <set>

namespace JSMedia {

using std::string;

namespace {

int Hex(char c)
{
   if (c >= '0' && c <= '9')
      return c - '0';
   if (c >= 'a' && c <= 'f')
      return c - 'a' + 10;
   if (c >= 'A' && c <= 'F')
      return c - 'A' + 10;
   return -1;
}

string UrlDecode(const string& s)
{
   string out;
   out.reserve(s.size());
   for (size_t i = 0; i < s.size(); i++)
   {
      if (s[i] == '%' && i + 2 < s.size() && Hex(s[i + 1]) >= 0 && Hex(s[i + 2]) >= 0)
      {
         out += static_cast<char>(Hex(s[i + 1]) * 16 + Hex(s[i + 2]));
         i += 2;
      }
      else
         out += s[i] == '+' ? ' ' : s[i];
   }
   return out;
}

class Message final
{
public:
   PSC_IMPLEMENT_REFCOUNT()

   explicit Message(const string& line)
      : m_raw(line)
   {
      const size_t query = line.find('?');
      m_command = line.substr(0, query);
      std::ranges::transform(m_command, m_command.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
      if (query == string::npos)
         return;
      const string payload = line.substr(query + 1);
      if (payload.starts_with("json="))
      {
         m_params["json"] = payload.substr(5);
         return;
      }
      size_t pos = 0;
      while (pos <= payload.size())
      {
         size_t end = payload.find('&', pos);
         if (end == string::npos)
            end = payload.size();
         const string pair = payload.substr(pos, end - pos);
         const size_t eq = pair.find('=');
         if (!pair.empty())
            m_params[UrlDecode(pair.substr(0, eq))] = eq == string::npos ? string() : UrlDecode(pair.substr(eq + 1));
         pos = end + 1;
      }
   }

   string GetCommand() const { return m_command; }
   string GetRawMessage() const { return m_raw; }
   string GetValue(const string& key) const
   {
      if (key == "RawMessage")
         return m_raw;
      const auto it = m_params.find(key);
      return it == m_params.end() ? string() : it->second;
   }

private:
   string m_raw;
   string m_command;
   std::map<string, string> m_params;
};

class Controller;
std::set<Controller*> controllers;

class Controller final
{
public:
   PSC_IMPLEMENT_REFCOUNT()

   Controller() { controllers.insert(this); }
   ~Controller() { controllers.erase(this); }

   void Connect(int, const string& executable) { Start(executable); }
   void Connect(int, const string&, const string& project) { Start(project); }
   void ConnectToBuild(int, const string& executable) { Start(executable); }
   void ConnectToDebug(int) { Start(string()); }

   void Disconnect() { m_connected = false; }

   void Send(const string& line)
   {
      if (!m_connected)
         return;
      PostToRuntime("bcp:" + line);
      RecordBcp("in", line);
      if (m_logging)
         LOGD("Send: " + line);
   }

   void EnableLogging() { m_logging = true; }
   void SetTimeFence(double seconds) { JSMedia::SetTimeFence(seconds); }
   bool GetConnected() const { return m_connected && IsRuntimeRunning(); }
   string GetLastError() const { return m_error; }

   Message* ReadMessage()
   {
      FlushRuntimeLog();
      string m;
      while (PopFromRuntime(m))
      {
         if (m.starts_with("bcp:"))
         {
            RecordBcp("out", m.substr(4));
            if (m_logging)
               LOGD("Received: " + m.substr(4));
            return new Message(m.substr(4));
         }
         LOGI("Media controller: " + m);
      }
      return nullptr;
   }

   void RegisterDisplay(const string& name, int width, int height, int id, bool isDmd)
   {
      string error;
      uint32_t before[2] = {}, after[2] = {};
      FirstDisplaySize(before[0], before[1]);
      if (!AddDisplay(name, width, height, id, isDmd, error))
         LOGE(error);
      else if (IsRuntimeRunning() && FirstDisplaySize(after[0], after[1]) && (after[0] != before[0] || after[1] != before[1]))
         ResizeRuntime(after[0], after[1]);
   }

   void ClearDisplays() { JSMedia::ClearDisplays(); }

   void Post(const string& message) { PostToRuntime(message); }

private:
   void Start(const string& hint)
   {
      m_error.clear();
      if (!IsRuntimeRunning())
      {
         const auto app = FindApp(hint);
         if (app.empty())
         {
            m_error = "No media controller app found for '" + hint + "' next to " + TableDirectory().string() + " (set [Plugin.JSMedia] App)";
            LOGE(m_error);
            return;
         }
         uint32_t w, h;
         if (!FirstDisplaySize(w, h))
         {
            string error;
            AddDisplay("JSMedia", 1280, 720, 0, false, error);
         }
         StartRuntime(app);
      }
      m_connected = true;
      PostToRuntime("connect");
   }

   bool m_connected = false;
   bool m_logging = false;
   string m_error;
};

}

#define PSC_VAR_SET_JSMedia_Message(variant, value) PSC_VAR_SET_object(Message, variant, value)

PSC_CLASS_START(JSMedia_Message, Message)
   PSC_PROP_R(string, Command)
   PSC_PROP_R(string, RawMessage)
   PSC_FUNCTION1(string, GetValue, string)
PSC_CLASS_END()

PSC_CLASS_START(JSMedia_Controller, Controller)
   PSC_FUNCTION2(void, Connect, int, string)
   PSC_FUNCTION3(void, Connect, int, string, string)
   PSC_FUNCTION2(void, ConnectToBuild, int, string)
   PSC_FUNCTION1(void, ConnectToDebug, int)
   PSC_FUNCTION0(void, Disconnect)
   PSC_FUNCTION1(void, Send, string)
   PSC_FUNCTION1(void, Post, string)
   PSC_FUNCTION0(void, EnableLogging)
   PSC_PROP_R(bool, Connected)
   PSC_PROP_W(double, TimeFence)
   PSC_PROP_R(string, LastError)
   PSC_FUNCTION0(JSMedia_Message, ReadMessage)
   PSC_FUNCTION5(void, RegisterDisplay, string, int, int, int, bool)
   PSC_FUNCTION0(void, ClearDisplays)
PSC_CLASS_END()

namespace {

constexpr const char* kOverrides[] = { "JSMedia.Controller", "BCP.Controller", "vpx_bcp_controller.VpxBcpController" };

}

void RegisterScriptClasses()
{
   if (!scriptApi)
      return;
   RegisterJSMedia_Message([](ScriptClassDef* scd) { scriptApi->RegisterScriptClass(scd); });
   RegisterJSMedia_Controller([](ScriptClassDef* scd) { scriptApi->RegisterScriptClass(scd); });
   JSMedia_Controller_SCD->CreateObject = []() { return static_cast<void*>(new Controller()); };
   scriptApi->SubmitTypeLibrary(endpointId);
   for (const char* name : kOverrides)
      scriptApi->SetCOMObjectOverride(name, JSMedia_Controller_SCD);
}

void UnregisterScriptClasses()
{
   if (!scriptApi)
      return;
   for (const char* name : kOverrides)
      scriptApi->SetCOMObjectOverride(name, nullptr);
   UnregisterJSMedia_Controller([](ScriptClassDef* scd) { scriptApi->UnregisterScriptClass(scd); });
   UnregisterJSMedia_Message([](ScriptClassDef* scd) { scriptApi->UnregisterScriptClass(scd); });
}

void DisconnectControllers()
{
   for (Controller* controller : controllers)
      controller->Disconnect();
}

}
