function loadSiteMap()
    local file = io.open("sitemap.json", "r")
    local sitemap = pandoc.json.decode(file:read())
    file:close()
    return sitemap
end
local resources = {
--  NAME        DIR        PREFIX MONOTYPE
    ["at"]    = {"fmt",    "@",   true},
    ["colon"] = {"fmt",    ":",   true},
    ["index"] = {"index",  "",    false},
    ["sym"]   = {"symbol", "",    true},
    ["topic"] = {"topic",  "",    false},
    ["type"]  = {"type",   "",    true},
    ["word"]  = {"word",   "",    true},

    ["tutorial"]={"tutorial",  "",false},
}


function Pandoc(doc)
    local sitemap = loadSiteMap()
    local file = sitemap.files[doc.meta.source]
    if file ~= nil then
        if file.next then
            doc.meta.next = sitemap["files"][file.next]
        end
        if file.prev then
            doc.meta.prev = sitemap["files"][file.prev]
        end
    end


    function MkLink(typ, el)
        local body = pandoc.utils.stringify(el)
        local title, name = string.match(body, "(.*) <(.*)>")
        if name == nil then
            title = typ[2] .. body
            name = body
        end
        if typ[3] then
            el = pandoc.Code(title)
        else
            el = title
        end
        local target = sitemap[typ[1]][name]
        if target then
            local url = sitemap["files"][target]["html"]
            return pandoc.Link(el, url)
        end
        return el
    end

    return doc:walk {
        Span = function (el)
            if #el.classes ~= 1 then
                return nil
            end

            local typ = el.classes:at(1)
            if resources[typ] ~= nil then
                return MkLink(resources[typ], el)
            end

            return nil
        end,

        DefinitionList = function (el)
            return {}
        end
    }
end

function dump(o)
   if type(o) == 'table' then
      local s = '{ '
      for k,v in pairs(o) do
         if type(k) ~= 'number' then k = '"'..k..'"' end
         s = s .. '['..k..'] = ' .. dump(v) .. ','
      end
      return s .. '} '
   else
      return tostring(o)
   end
end

function table.shallow_copy(t)
    local t2 = {}
    for k,v in pairs(t) do
        t2[k] = v
    end
    return t2
end

